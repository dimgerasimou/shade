/* See LICENSE file for copyright and license details. */

/* ~/.config/shade/config: INI sections named after a device ("eDP-1",
 * "kbd", a sysfs name) or a kind ("backlight", "leds", "ddc"); a device
 * section wins over its kind's. Keys: curve, min, fade, on_change. */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "device.h"
#include "util.h"

#define MAXENTRIES 128

typedef struct {
	char section[64];
	char key[32];
	char value[MAXHOOK];
} Entry;

static Entry entries[MAXENTRIES];
static int   nentries;

static char *trim(char *s);
static void  apply(Settings *s, const char *section);

static const char *kindnames[] = {
	[DEV_BACKLIGHT] = "backlight",
	[DEV_LEDS]      = "leds",
	[DEV_DDC]       = "ddc",
};

static char *
trim(char *s)
{
	char *e;

	while (isspace((unsigned char)*s))
		s++;
	for (e = s + strlen(s); e > s && isspace((unsigned char)e[-1]); e--)
		;
	*e = '\0';
	return s;
}

static void
apply(Settings *s, const char *section)
{
	int i;

	for (i = 0; i < nentries; i++) {
		if (strcmp(entries[i].section, section))
			continue;
		if (!strcmp(entries[i].key, "curve"))
			s->curve = atof(entries[i].value);
		else if (!strcmp(entries[i].key, "min"))
			s->min = atoi(entries[i].value);
		else if (!strcmp(entries[i].key, "fade"))
			s->fade = atoi(entries[i].value);
		else if (!strcmp(entries[i].key, "on_change"))
			snprintf(s->onchange, sizeof(s->onchange), "%s", entries[i].value);
	}
	if (s->curve <= 0)
		s->curve = 1;
	if (s->min < 0)
		s->min = 0;
	if (s->min > 100)
		s->min = 100;
	if (s->fade < 0)
		s->fade = 0;
	if (s->fade > 5000)
		s->fade = 5000;
}

void
confload(void)
{
	char path[4096], line[1024], section[64] = "", *p, *eq, *key;
	const char *base = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	FILE *f;
	int lineno = 0;

	if (base && *base)
		snprintf(path, sizeof(path), "%s/shade/config", base);
	else if (home)
		snprintf(path, sizeof(path), "%s/.config/shade/config", home);
	else
		return;
	if (!(f = fopen(path, "r")))
		return;

	while (fgets(line, sizeof(line), f)) {
		lineno++;
		p = trim(line);
		if (!*p || *p == '#' || *p == ';')
			continue;
		if (*p == '[') {
			if (!(eq = strchr(p, ']'))) {
				warn("%s:%d: bad section", path, lineno);
				continue;
			}
			*eq = '\0';
			snprintf(section, sizeof(section), "%s", trim(p + 1));
			continue;
		}
		if (!(eq = strchr(p, '='))) {
			warn("%s:%d: expected key = value", path, lineno);
			continue;
		}
		*eq = '\0';
		key = trim(p);
		if (strcmp(key, "curve") && strcmp(key, "min") && strcmp(key, "fade")
		    && strcmp(key, "on_change")) {
			warn("%s:%d: unknown key %s", path, lineno, key);
			continue;
		}
		if (!*section || nentries == MAXENTRIES)
			continue;
		snprintf(entries[nentries].section, sizeof(entries[0].section), "%s", section);
		snprintf(entries[nentries].key, sizeof(entries[0].key), "%s", key);
		snprintf(entries[nentries].value, sizeof(entries[0].value), "%s", trim(eq + 1));
		nentries++;
	}
	fclose(f);
}

void
conffor(const char *name, const char *sysname, int kind, Settings *s)
{
	s->curve = 1;
	s->min = kind == DEV_BACKLIGHT ? 1 : 0;   /* a backlight at 0 can be black */
	s->fade = 0;
	s->onchange[0] = '\0';

	apply(s, kindnames[kind]);
	if (strcmp(sysname, name))
		apply(s, sysname);
	apply(s, name);
}
