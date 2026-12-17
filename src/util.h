/* See LICENSE file for copyright and license details. */

#pragma once

#include <stddef.h>
#include <sys/types.h>

#define LENGTH(x) (sizeof(x) / sizeof((x)[0]))

/* Prints a message to stderr and exits with 1. */
[[noreturn]] void die(const char *fmt, ...);

/* Prints a message to stderr. */
void warn(const char *fmt, ...);

void msleep(long ms);

/* Returns 0, or -1 if the file cannot be read or holds no number. */
int read_long(const char *path, long *out);

/* Reads up to `size` bytes. Returns how many, or -1. */
ssize_t read_file(const char *path, unsigned char *buf, size_t size);

/* Returns 0, or -1 if not all of `str` was written. */
int write_string(const char *path, const char *str);

/*
 * Puts $XDG_RUNTIME_DIR/shade/<name><suffix> in `buf`, creating the
 * directory. What is kept there is gone after logout.
 *
 * Returns 0, or -1.
 */
int runtime_path(char *buf, size_t size, const char *name, const char *suffix);

/* "/sys", or $SHADE_SYSFS for the tests. */
const char *sysfs(void);
