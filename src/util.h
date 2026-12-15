/* See LICENSE file for copyright and license details. */

#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <sys/types.h>

#define LENGTH(x) (sizeof(x) / sizeof((x)[0]))

void        die(const char *fmt, ...);
void        msleep(long ms);
int         readlong(const char *path, long *out);
ssize_t     readfile(const char *path, unsigned char *buf, size_t size);
int         rundir(char *buf, size_t size, const char *name, const char *suffix);
const char *sysfs(void);
void        warn(const char *fmt, ...);
int         writestr(const char *path, const char *str);

#endif
