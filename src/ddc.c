/* See LICENSE file for copyright and license details. */

#define _DEFAULT_SOURCE

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/i2c-dev.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "ddc.h"
#include "util.h"

static constexpr int ADDR_EDID    = 0x50;
static constexpr int ADDR_DDCCI   = 0x37;
static constexpr unsigned char HOST_DEST    = 0x51; /* destination byte of every request */
static constexpr unsigned char HOST_REPLY   = 0x50; /* virtual host address in reply checksums */
static constexpr unsigned char DISPLAY_ADDR = 0x6e; /* 0x37 << 1 */
static constexpr int EDID_SIZE    = 128;
static constexpr int RETRIES      = 3;
static constexpr long REPLY_WAIT  = 40; /* ms the display may take to prepare a reply */
static constexpr long WRITE_WAIT  = 50; /* ms to leave the display after a set */

static int  bus_is_gpu(int bus);
static int  edid_matches(int bus, const unsigned char *want);
static int  open_bus(int bus, int addr);
static int  read_int(const char *path, int *out);

/* Only buses whose adapter hangs off a display controller (PCI class 0x03)
 * are probed, so an SPD EEPROM or a sensor on the SMBus is never touched. */
static int
bus_is_gpu(int bus)
{
	char path[PATH_MAX], real[PATH_MAX], file[PATH_MAX + 8], *slash;
	int class;

	snprintf(path, sizeof(path), "%s/class/i2c-dev/i2c-%d/device", sysfs(), bus);
	if (!realpath(path, real))
		return 0;
	while ((slash = strrchr(real, '/')) && slash != real) {
		snprintf(file, sizeof(file), "%s/class", real);
		if (read_int(file, &class) == 0)
			return (class >> 16) == 0x03;
		*slash = '\0';
	}
	return 0;
}

static int
edid_matches(int bus, const unsigned char *want)
{
	unsigned char off = 0, got[EDID_SIZE];
	int fd, ok;

	if ((fd = open_bus(bus, ADDR_EDID)) < 0)
		return 0;
	ok = write(fd, &off, 1) == 1 && read(fd, got, sizeof(got)) == (ssize_t)sizeof(got)
	     && !memcmp(got, want, sizeof(got));
	close(fd);
	return ok;
}

static int
open_bus(int bus, int addr)
{
	char dev[32];
	int fd;

	snprintf(dev, sizeof(dev), "/dev/i2c-%d", bus);
	if ((fd = open(dev, O_RDWR | O_CLOEXEC)) < 0)
		return -1;
	if (ioctl(fd, I2C_SLAVE, addr) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

/* sysfs numbers in any base: "0x030000" for a PCI class. */
static int
read_int(const char *path, int *out)
{
	char buf[32], *end;
	ssize_t n;
	long v;

	if ((n = read_file(path, (unsigned char *)buf, sizeof(buf) - 1)) <= 0)
		return -1;
	buf[n] = '\0';
	v = strtol(buf, &end, 0);
	if (end == buf)
		return -1;
	*out = (int)v;
	return 0;
}

/* The connector's own "ddc" link where the driver has one (i915, amdgpu),
 * else (nvidia) the display controller's bus with the same EDID. */
int
ddc_find_bus(const char *connector)
{
	char path[PATH_MAX], link[PATH_MAX], *base;
	unsigned char edid[EDID_SIZE];
	struct dirent *e;
	DIR *d;
	ssize_t n;
	int bus = -1;

	snprintf(path, sizeof(path), "%s/class/drm/%s/ddc", sysfs(), connector);
	if ((n = readlink(path, link, sizeof(link) - 1)) > 0) {
		link[n] = '\0';
		if ((base = strrchr(link, '/')) && sscanf(base, "/i2c-%d", &bus) == 1)
			return bus;
	}

	snprintf(path, sizeof(path), "%s/class/drm/%s/edid", sysfs(), connector);
	if (read_file(path, edid, sizeof(edid)) != (ssize_t)sizeof(edid))
		return -1;

	snprintf(path, sizeof(path), "%s/class/i2c-dev", sysfs());
	if (!(d = opendir(path)))
		return -1;
	while ((e = readdir(d))) {
		int b;

		if (sscanf(e->d_name, "i2c-%d", &b) != 1 || !bus_is_gpu(b))
			continue;
		if (edid_matches(b, edid)) {
			bus = b;
			break;
		}
	}
	closedir(d);
	return bus;
}

int
ddc_get(int bus, unsigned char vcp, long *cur, long *max)
{
	unsigned char req[5], rep[11], chk;
	int fd, try, i;

	req[0] = HOST_DEST;
	req[1] = 0x82;          /* 0x80 | 2 data bytes */
	req[2] = 0x01;          /* Get VCP Feature */
	req[3] = vcp;
	req[4] = DISPLAY_ADDR ^ req[0] ^ req[1] ^ req[2] ^ req[3];

	if ((fd = open_bus(bus, ADDR_DDCCI)) < 0)
		return -1;
	for (try = 0; try < RETRIES; try++) {
		if (try)
			msleep(WRITE_WAIT);
		if (write(fd, req, sizeof(req)) != (ssize_t)sizeof(req))
			continue;
		msleep(REPLY_WAIT);
		if (read(fd, rep, sizeof(rep)) != (ssize_t)sizeof(rep))
			continue;
		/* 6e 88 02 <result> <vcp> <type> <max hi lo> <cur hi lo> <chk> */
		for (chk = HOST_REPLY, i = 0; i < 10; i++)
			chk ^= rep[i];
		if (rep[0] != DISPLAY_ADDR || rep[1] != 0x88 || rep[2] != 0x02
		    || rep[3] != 0x00 || rep[4] != vcp || chk != rep[10])
			continue;
		*max = rep[6] << 8 | rep[7];
		*cur = rep[8] << 8 | rep[9];
		close(fd);
		msleep(WRITE_WAIT);
		return 0;
	}
	close(fd);
	return -1;
}

int
ddc_set(int bus, unsigned char vcp, long val)
{
	unsigned char req[7];
	int fd, try, ok = 0;

	req[0] = HOST_DEST;
	req[1] = 0x84;          /* 0x80 | 4 data bytes */
	req[2] = 0x03;          /* Set VCP Feature */
	req[3] = vcp;
	req[4] = (unsigned char)(val >> 8);
	req[5] = (unsigned char)val;
	req[6] = DISPLAY_ADDR ^ req[0] ^ req[1] ^ req[2] ^ req[3] ^ req[4] ^ req[5];

	if ((fd = open_bus(bus, ADDR_DDCCI)) < 0)
		return -1;
	for (try = 0; try < RETRIES && !ok; try++) {
		if (try)
			msleep(WRITE_WAIT);
		ok = write(fd, req, sizeof(req)) == (ssize_t)sizeof(req);
	}
	close(fd);
	msleep(WRITE_WAIT);
	return ok ? 0 : -1;
}
