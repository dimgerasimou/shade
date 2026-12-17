/* See LICENSE file for copyright and license details. */

#pragma once

static constexpr int MAXHOOK = 512;

typedef struct {
	double curve;     /* percent = 100 * (raw/max)^(1/curve) */
	int    min;       /* percent */
	int    fade;      /* ms */
	char   on_change[MAXHOOK];
} Settings;

/*
 * Reads $XDG_CONFIG_HOME/shade/config.ini, if there is one. Unknown keys
 * are reported with their line and skipped.
 */
void config_load(void);

/*
 * Fills `s` for a device: the defaults, then the section of its kind, of
 * its sysfs name and of its name, each overriding the one before.
 */
void config_settings(const char *name, const char *sysname, int kind, Settings *s);
