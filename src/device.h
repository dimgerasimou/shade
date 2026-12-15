/* See LICENSE file for copyright and license details. */

#ifndef DEVICE_H
#define DEVICE_H

#include "config.h"

enum { DEV_BACKLIGHT, DEV_LEDS, DEV_DDC };

#define MAXDEVICES 16

typedef struct {
	char     name[64];      /* what targets match: output name, "kbd", ... */
	char     sysname[128];  /* backlight/led name, or the DRM connector */
	int      kind;
	int      bus;           /* DDC: i2c bus, -1 until looked up */
	long     max;           /* 0 until known */
	Settings set;
} Device;

int  devscan(Device *devs, int max);
int  devget(Device *d, long *raw, int fresh);
int  devset(Device *d, long raw);
int  devlock(const Device *d);
const char *devkind(const Device *d);

#endif
