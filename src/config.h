/* See LICENSE file for copyright and license details. */

#ifndef CONFIG_H
#define CONFIG_H

#define MAXHOOK 512

/* Per-device settings from ~/.config/shade/config, by section name. */
typedef struct {
	double curve;           /* percent = 100 * (raw/max)^(1/curve) */
	int    min;             /* lowest percent up/down/set will go to */
	int    fade;            /* ms dim and restore take; 0 jumps */
	char   onchange[MAXHOOK];
} Settings;

void confload(void);
void conffor(const char *name, const char *sysname, int kind, Settings *s);

#endif
