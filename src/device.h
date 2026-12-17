/* See LICENSE file for copyright and license details. */

#pragma once

#include "config.h"

static constexpr int MAXDEVICES = 16;

enum { DEV_BACKLIGHT, DEV_LEDS, DEV_DDC };

typedef struct {
	char     name[64];     /* "eDP-1", "HDMI-A-1", "kbd" */
	char     sysname[128]; /* backlight or LED name, or the DRM connector */
	int      kind;
	int      bus;          /* -1 until looked up */
	long     max;          /* 0 until known */
	Settings set;
} Device;

/*
 * Finds the backlights, the connected external monitors and the keyboard
 * backlight, in that order, and gives each its settings.
 *
 * Returns how many it put in `devs`.
 */
int device_scan(Device *devs, int max);

/*
 * Reads the raw level. A monitor is asked only the first time in a
 * session, or with `fresh`; after that the last level is remembered.
 *
 * Returns 0, or -1 if it cannot be read.
 */
[[nodiscard]] int device_get(Device *d, long *raw, bool fresh);

/*
 * Writes the raw level, clamped to the device's range, through logind
 * when sysfs is not writable.
 *
 * Returns 0, or -1 on failure.
 */
[[nodiscard]] int device_set(Device *d, long raw);

/*
 * Waits until no other shade works on `d`.
 *
 * Returns the lock's descriptor, to close when done, or -1.
 */
int device_lock(const Device *d);

/* "backlight", "leds" or "ddc". */
const char *device_kind(const Device *d);
