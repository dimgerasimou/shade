/* See LICENSE file for copyright and license details. */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "util.h"

static void
vwarn(const char *fmt, va_list ap)
{
	fputs("shade: ", stderr);
	vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
}

void
die(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vwarn(fmt, ap);
	va_end(ap);
	exit(1);
}

void
msleep(long ms)
{
	struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };

	while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
		;
}

int
readlong(const char *path, long *out)
{
	FILE *f;
	int ok;

	if (!(f = fopen(path, "r")))
		return -1;
	ok = fscanf(f, "%ld", out) == 1;
	fclose(f);
	return ok ? 0 : -1;
}

ssize_t
readfile(const char *path, unsigned char *buf, size_t size)
{
	ssize_t n;
	int fd;

	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return -1;
	n = read(fd, buf, size);
	close(fd);
	return n;
}

/* $XDG_RUNTIME_DIR/shade/<name><suffix>, creating the directory. Runtime,
 * so saved values and caches are gone after logout or a reboot. */
int
rundir(char *buf, size_t size, const char *name, const char *suffix)
{
	const char *base = getenv("XDG_RUNTIME_DIR");
	char dir[4096];
	int n;

	if (!base || !*base)
		base = "/tmp";
	snprintf(dir, sizeof(dir), "%s/shade", base);
	if (mkdir(dir, 0700) < 0 && errno != EEXIST)
		return -1;
	n = snprintf(buf, size, "%s/%s%s", dir, name, suffix);
	return n < 0 || (size_t)n >= size ? -1 : 0;
}

/* SHADE_SYSFS points the device scan at a fake tree, for the tests. */
const char *
sysfs(void)
{
	const char *s = getenv("SHADE_SYSFS");

	return s && *s ? s : "/sys";
}

void
warn(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vwarn(fmt, ap);
	va_end(ap);
}

int
writestr(const char *path, const char *str)
{
	size_t len = strlen(str);
	ssize_t n;
	int fd;

	if ((fd = open(path, O_WRONLY | O_CLOEXEC)) < 0)
		return -1;
	n = write(fd, str, len);
	if (close(fd) < 0 || n < 0 || (size_t)n != len)
		return -1;
	return 0;
}
