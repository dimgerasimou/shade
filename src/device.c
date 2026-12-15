/* See LICENSE file for copyright and license details. */

/* Finding devices and reading/writing their raw brightness. Backlights and
 * LEDs through sysfs (or logind when sysfs is not writable for us), external
 * monitors through DDC/CI. */

#define _DEFAULT_SOURCE

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <systemd/sd-bus.h>
#include <unistd.h>

#include "ddc.h"
#include "device.h"
#include "util.h"

static int      add(Device *devs, int n, int max, const char *name, const char *sysname, int kind);
static int      cachedbus(Device *d);
static int      connector(const char *path, char *out, size_t size);
static uint32_t edidhash(const char *sysname);
static int      exists(const Device *devs, int n, const char *name);
static int      logindset(const char *subsys, const char *name, long val);
static void     scanclass(Device *devs, int *n, int max, int kind);
static void     scandrm(Device *devs, int *n, int max);
static int      skipconnector(const char *conn);
static const char *subsys(const Device *d);

static int
add(Device *devs, int n, int max, const char *name, const char *sysname, int kind)
{
	Device *d;

	if (n >= max)
		return n;
	d = &devs[n];
	memset(d, 0, sizeof(*d));
	snprintf(d->name, sizeof(d->name), "%s", exists(devs, n, name) ? sysname : name);
	snprintf(d->sysname, sizeof(d->sysname), "%s", sysname);
	d->kind = kind;
	d->bus = -1;
	conffor(d->name, d->sysname, kind, &d->set);
	return n + 1;
}

/* The bus found last time, kept with a hash of the EDID it was found for:
 * a different monitor on the same connector means a new lookup. */
static int
cachedbus(Device *d)
{
	char path[PATH_MAX];
	unsigned long hash;
	uint32_t want;
	FILE *f;
	int bus;

	if (d->bus >= 0)
		return d->bus;
	want = edidhash(d->sysname);
	if (rundir(path, sizeof(path), d->name, ".bus") < 0)
		return -1;
	if ((f = fopen(path, "r"))) {
		if (fscanf(f, "%d %lx", &bus, &hash) == 2 && (uint32_t)hash == want)
			d->bus = bus;
		fclose(f);
	}
	if (d->bus >= 0)
		return d->bus;
	if ((d->bus = ddcbus(d->sysname)) < 0)
		return -1;
	if ((f = fopen(path, "w"))) {
		fprintf(f, "%d %x\n", d->bus, want);
		fclose(f);
	}
	return d->bus;
}

/* "eDP-1" from .../drm/card1/card1-eDP-1/intel_backlight, the connector a
 * backlight belongs to. */
static int
connector(const char *path, char *out, size_t size)
{
	char real[PATH_MAX], *slash, *parent, *dash;

	if (!realpath(path, real) || !(slash = strrchr(real, '/')))
		return -1;
	*slash = '\0';
	parent = (slash = strrchr(real, '/')) ? slash + 1 : real;
	if (strncmp(parent, "card", 4) || !(dash = strchr(parent, '-')))
		return -1;
	snprintf(out, size, "%s", dash + 1);
	return 0;
}

static uint32_t
edidhash(const char *sysname)
{
	unsigned char edid[256];
	char path[PATH_MAX];
	uint32_t h = 2166136261u;
	ssize_t i, n;

	snprintf(path, sizeof(path), "%s/class/drm/%s/edid", sysfs(), sysname);
	if ((n = readfile(path, edid, sizeof(edid))) < 0)
		n = 0;
	for (i = 0; i < n; i++)
		h = (h ^ edid[i]) * 16777619u;
	return h;
}

static int
exists(const Device *devs, int n, const char *name)
{
	int i;

	for (i = 0; i < n; i++)
		if (!strcmp(devs[i].name, name))
			return 1;
	return 0;
}

static int
logindset(const char *sub, const char *name, long val)
{
	sd_bus_error err = SD_BUS_ERROR_NULL;
	sd_bus *bus = NULL;
	int r;

	if ((r = sd_bus_open_system(&bus)) >= 0)
		r = sd_bus_call_method(bus, "org.freedesktop.login1",
		                       "/org/freedesktop/login1/session/auto",
		                       "org.freedesktop.login1.Session", "SetBrightness",
		                       &err, NULL, "ssu", sub, name, (uint32_t)val);
	if (r < 0)
		warn("%s/%s: %s", sub, name, err.message ? err.message : strerror(-r));
	sd_bus_error_free(&err);
	sd_bus_unref(bus);
	return r < 0 ? -1 : 0;
}

/* Backlights on a DRM connector, named after it ("eDP-1"); LEDs only when
 * they are a keyboard backlight ("kbd"). */
static void
scanclass(Device *devs, int *n, int max, int kind)
{
	char dir[1024], path[PATH_MAX], name[64];
	struct dirent *e;
	DIR *d;
	int pass;

	snprintf(dir, sizeof(dir), "%s/class/%s", sysfs(), kind == DEV_LEDS ? "leds" : "backlight");
	for (pass = 0; pass < 2; pass++) {
		/* a backlight on no connector (acpi_video0, a vendor one) is
		 * usually a second handle on the same panel: only used when
		 * there is nothing better */
		if (pass && kind == DEV_BACKLIGHT && *n > 0)
			return;
		if (!(d = opendir(dir)))
			return;
		while ((e = readdir(d))) {
			int onconn, before;

			if (e->d_name[0] == '.')
				continue;
			snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
			before = *n;
			if (kind == DEV_LEDS) {
				if (pass || !strstr(e->d_name, "kbd_backlight"))
					continue;
				*n = add(devs, *n, max, "kbd", e->d_name, kind);
			} else {
				onconn = connector(path, name, sizeof(name)) == 0;
				if (onconn != !pass)
					continue;
				*n = add(devs, *n, max, onconn ? name : e->d_name, e->d_name, kind);
			}
			if (*n == before)
				continue;
			snprintf(path, sizeof(path), "%s/%s/max_brightness", dir, e->d_name);
			if (readlong(path, &devs[*n - 1].max) < 0 || devs[*n - 1].max <= 0)
				(*n)--;
		}
		closedir(d);
	}
}

/* Connected external outputs; their brightness is a DDC/CI question. */
static void
scandrm(Device *devs, int *n, int max)
{
	char dir[1024], path[PATH_MAX], status[32];
	struct dirent **list;
	const char *conn;
	ssize_t len;
	int i, count;

	snprintf(dir, sizeof(dir), "%s/class/drm", sysfs());
	if ((count = scandir(dir, &list, NULL, alphasort)) < 0)
		return;
	for (i = 0; i < count; i++) {
		if (strncmp(list[i]->d_name, "card", 4) || !(conn = strchr(list[i]->d_name, '-'))
		    || skipconnector(++conn))
			goto next;
		snprintf(path, sizeof(path), "%s/%s/status", dir, list[i]->d_name);
		if ((len = readfile(path, (unsigned char *)status, sizeof(status) - 1)) <= 0)
			goto next;
		status[len] = '\0';
		if (strncmp(status, "connected", 9))
			goto next;
		*n = add(devs, *n, max, conn, list[i]->d_name, DEV_DDC);
next:
		free(list[i]);
	}
	free(list);
}

/* Built-in panels have a backlight, not DDC; writeback is not a display. */
static int
skipconnector(const char *conn)
{
	return !strncmp(conn, "eDP", 3) || !strncmp(conn, "LVDS", 4)
	       || !strncmp(conn, "DSI", 3) || !strncmp(conn, "Writeback", 9);
}

static const char *
subsys(const Device *d)
{
	return d->kind == DEV_LEDS ? "leds" : "backlight";
}

const char *
devkind(const Device *d)
{
	return d->kind == DEV_DDC ? "ddc" : subsys(d);
}

/* For DDC the last value read or written is kept in the runtime dir, so
 * the monitor is asked only once per session (or with fresh). */
int
devget(Device *d, long *raw, int fresh)
{
	char path[PATH_MAX];
	long cur, max;
	FILE *f;

	if (d->kind != DEV_DDC) {
		snprintf(path, sizeof(path), "%s/class/%s/%s/brightness", sysfs(), subsys(d), d->sysname);
		return readlong(path, raw);
	}

	if (rundir(path, sizeof(path), d->name, ".value") < 0)
		return -1;
	if (!fresh && (f = fopen(path, "r"))) {
		int ok = fscanf(f, "%ld %ld", &cur, &max) == 2 && max > 0;

		fclose(f);
		if (ok) {
			d->max = max;
			*raw = cur;
			return 0;
		}
	}
	if (cachedbus(d) < 0 || ddcget(d->bus, VCP_BRIGHTNESS, &cur, &max) < 0 || max <= 0) {
		/* a stale bus number is the likely cause: look again next time */
		if (rundir(path, sizeof(path), d->name, ".bus") == 0)
			unlink(path);
		return -1;
	}
	d->max = max;
	*raw = cur;
	if (rundir(path, sizeof(path), d->name, ".value") == 0 && (f = fopen(path, "w"))) {
		fprintf(f, "%ld %ld\n", cur, max);
		fclose(f);
	}
	return 0;
}

int
devlock(const Device *d)
{
	char path[PATH_MAX];
	int fd;

	if (rundir(path, sizeof(path), d->name, ".lock") < 0
	    || (fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600)) < 0)
		return -1;
	if (flock(fd, LOCK_EX) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

int
devset(Device *d, long raw)
{
	char path[PATH_MAX], val[32];
	long cur;
	FILE *f;

	if (raw < 0)
		raw = 0;
	if (d->max > 0 && raw > d->max)
		raw = d->max;

	if (d->kind != DEV_DDC) {
		snprintf(path, sizeof(path), "%s/class/%s/%s/brightness", sysfs(), subsys(d), d->sysname);
		snprintf(val, sizeof(val), "%ld", raw);
		if (writestr(path, val) == 0)
			return 0;
		if (errno != EACCES && errno != EPERM && errno != EROFS)
			return -1;
		return logindset(subsys(d), d->sysname, raw);
	}

	if (devget(d, &cur, 0) == 0 && cur == raw)
		return 0;
	if (cachedbus(d) < 0 || ddcset(d->bus, VCP_BRIGHTNESS, raw) < 0)
		return -1;
	if (rundir(path, sizeof(path), d->name, ".value") == 0 && (f = fopen(path, "w"))) {
		fprintf(f, "%ld %ld\n", raw, d->max);
		fclose(f);
	}
	return 0;
}

int
devscan(Device *devs, int max)
{
	int n = 0;

	scanclass(devs, &n, max, DEV_BACKLIGHT);
	scandrm(devs, &n, max);
	scanclass(devs, &n, max, DEV_LEDS);
	return n;
}
