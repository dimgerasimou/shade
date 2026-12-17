/* shade
 * Copyright (c) 2026 Dimitris Gerasimou
 * Licensed under the GNU General Public License v3.
 *
 * Brightness in percent for every device that has one: backlights, external
 * monitors over DDC/CI and the keyboard backlight. dim and restore are for
 * idle managers: the first dim saves the level, restore puts it back.
 *
 * Every command is first planned for each device it targets, then carried
 * out for all of them together, so their fades run side by side.
 *
 * To understand everything, start reading main().
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "config.h"
#include "device.h"
#include "util.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

static constexpr long VERIFY_WAIT  = 150; /* ms before checking a restored value stuck */
static constexpr int  VERIFY_TRIES = 3;

enum { CMD_LIST, CMD_GET, CMD_SET, CMD_UP, CMD_DOWN, CMD_DIM, CMD_RESTORE };

static constexpr int FADE_STEP      = 16; /* ms between fade steps, about 60 Hz */
static constexpr int FADE_MIN_RANGE = 20; /* fewer raw levels than this: no fade */

/* What one command does to one device. */
typedef struct {
	Device *d;
	long    from, to;
	long    at;         /* last value written during a fade */
	int     fade;       /* ms */
	bool    verify;     /* restore: check the value stayed */
	int     result;     /* raw value to print, -1 error, -2 nothing to do */
} Plan;

static Device devs[MAXDEVICES];
static int    ndevs;
static bool   quiet, fresh;
static int    fade_option = -1;

static void   execute(Plan *plans, int n);
static double percent_of(const Device *d, long raw);
static void   plan(Plan *p, int cmd, double value);
static void   print(const Device *d, long raw, int named);
static long   raw_of(const Device *d, double p);
static void   run_on_change(const Device *d, long raw);
static int    saved_path(const Device *d, char *buf, size_t size);
static int    select_targets(int argc, char *argv[], int *sel, int all);
[[noreturn]] static void usage(void);
static double parse_percent(const char *s);

/* Jumps first (monitors, which fade by themselves and must not get a stream
 * of DDC writes, and coarse LEDs), then steps every fading device together
 * in percent, so the fade follows the curve. A restore is checked once more
 * at the end: a panel waking from DPMS may get its old level back from the
 * driver right after. */
static void
execute(Plan *plans, int n)
{
	int i, try, steps, s, longest = 0;
	long raw, cur;
	double a, b;

	for (i = 0; i < n; i++) {
		Plan *p = &plans[i];

		if (p->result < 0 || p->to == p->from)
			continue;
		if (p->d->kind == DEV_DDC || p->d->max < FADE_MIN_RANGE)
			p->fade = 0;
		p->at = p->from;
		if (p->fade > longest)
			longest = p->fade;
		if (!p->fade && device_set(p->d, p->to) < 0)
			p->result = -1;
	}

	steps = longest / FADE_STEP;
	for (s = 1; s <= steps; s++) {
		msleep(FADE_STEP);
		for (i = 0; i < n; i++) {
			Plan *p = &plans[i];

			if (p->result < 0 || !p->fade || p->to == p->from)
				continue;
			a = percent_of(p->d, p->from);
			b = percent_of(p->d, p->to);
			if (s * FADE_STEP >= p->fade)
				raw = p->to;
			else
				raw = raw_of(p->d, a + (b - a) * s * FADE_STEP / p->fade);
			if (raw != p->at && device_set(p->d, raw) < 0)
				p->result = -1;
			p->at = raw;
		}
	}
	for (i = 0; i < n; i++) {
		Plan *p = &plans[i];

		if (p->result >= 0 && p->fade && p->at != p->to && device_set(p->d, p->to) < 0)
			p->result = -1;
	}

	for (try = 0; try < VERIFY_TRIES; try++) {
		bool again = false;

		for (i = 0; i < n; i++)
			again |= plans[i].verify && plans[i].result >= 0 && plans[i].d->kind != DEV_DDC;
		if (!again)
			break;
		msleep(VERIFY_WAIT);
		for (i = 0; i < n; i++) {
			Plan *p = &plans[i];

			if (!p->verify || p->result < 0 || p->d->kind == DEV_DDC)
				continue;
			if (device_get(p->d, &cur, 1) == 0 && cur == p->to)
				p->verify = false;
			else if (device_set(p->d, p->to) < 0)
				p->result = -1;
		}
	}

	for (i = 0; i < n; i++)
		if (plans[i].result >= 0 && plans[i].to != plans[i].from)
			run_on_change(plans[i].d, plans[i].to);
}

static double
percent_of(const Device *d, long raw)
{
	double f;

	if (d->max <= 0)
		return 0;
	f = (double)raw / (double)d->max;
	if (d->set.curve != 1)
		f = pow(f, 1 / d->set.curve);
	return f * 100;
}

/* set/up/down: a step too small to move a coarse device (an LED with four
 * levels) still moves it by one. dim: only ever lowers, and the first dim
 * saves the level restore goes back to. */
static void
plan(Plan *p, int cmd, double v)
{
	char path[4096];
	long floor;
	double x;
	FILE *f;

	p->verify = false;
	p->fade = 0;
	if (cmd == CMD_RESTORE) {
		if (saved_path(p->d, path, sizeof(path)) < 0 || read_long(path, &p->to) < 0) {
			p->result = -2;
			return;
		}
		unlink(path);
	}
	if (device_get(p->d, &p->from, fresh) < 0) {
		p->result = -1;
		return;
	}

	switch (cmd) {
	case CMD_GET:
		p->to = p->from;
		break;
	case CMD_RESTORE:
		p->verify = true;
		p->fade = p->d->set.fade;
		break;
	case CMD_DIM:
		p->to = raw_of(p->d, v);
		p->fade = p->d->set.fade;
		if (p->to >= p->from) {
			p->to = p->from;
			break;
		}
		if (saved_path(p->d, path, sizeof(path)) == 0 && access(path, F_OK) < 0
		    && (f = fopen(path, "w"))) {
			fprintf(f, "%ld\n", p->from);
			fclose(f);
		}
		break;
	default:
		x = percent_of(p->d, p->from);
		x = cmd == CMD_SET ? v : cmd == CMD_UP ? x + v : x - v;
		x = x > 100 ? 100 : x < 0 ? 0 : x;
		p->to = raw_of(p->d, x);
		if (p->to == p->from && cmd == CMD_UP && v > 0)
			p->to = p->from + 1;
		else if (p->to == p->from && cmd == CMD_DOWN && v > 0)
			p->to = p->from - 1;
		floor = raw_of(p->d, p->d->set.min);
		if (p->to < floor)
			p->to = floor;
		break;
	}
	if (p->to > p->d->max)
		p->to = p->d->max;
	if (p->to < 0)
		p->to = 0;
	if (fade_option >= 0 && cmd != CMD_GET)
		p->fade = fade_option;
	p->result = 0;
}

static void
print(const Device *d, long raw, int named)
{
	if (quiet)
		return;
	if (named)
		printf("%s %ld\n", d->name, lround(percent_of(d, raw)));
	else
		printf("%ld\n", lround(percent_of(d, raw)));
}

static long
raw_of(const Device *d, double p)
{
	double f = p / 100;

	if (d->set.curve != 1)
		f = pow(f, d->set.curve);
	return lround(f * (double)d->max);
}

static void
run_on_change(const Device *d, long raw)
{
	char percent[16];
	pid_t pid;

	if (!d->set.on_change[0])
		return;
	snprintf(percent, sizeof(percent), "%ld", lround(percent_of(d, raw)));
	if ((pid = fork()) == 0) {
		setenv("SHADE_DEVICE", d->name, 1);
		setenv("SHADE_PERCENT", percent, 1);
		execl("/bin/sh", "sh", "-c", d->set.on_change, nullptr);
		_exit(127);
	}
	if (pid > 0)
		while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR)
			;
}

static int
saved_path(const Device *d, char *buf, size_t size)
{
	return runtime_path(buf, size, d->name, ".saved");
}

/* Targets: a device name, its sysfs name, "kbd", "displays" or "all". With
 * none, all devices or the first one. Returns the number selected. */
static int
select_targets(int argc, char *argv[], int *sel, int all)
{
	int i, j, n = 0, hit;

	if (argc == 0) {
		for (i = 0; i < ndevs; i++)
			sel[i] = all || i == 0;
		return all ? ndevs : ndevs > 0;
	}
	for (j = 0; j < argc; j++) {
		hit = 0;
		for (i = 0; i < ndevs; i++) {
			if (!strcmp(argv[j], "all")
			    || (!strcmp(argv[j], "displays") && devs[i].kind != DEV_LEDS)
			    || !strcmp(argv[j], devs[i].name) || !strcmp(argv[j], devs[i].sysname)) {
				hit = 1;
				if (!sel[i])
					n++;
				sel[i] = 1;
			}
		}
		if (!hit)
			die("no device %s (see shade list)", argv[j]);
	}
	return n;
}

static void
usage(void)
{
	fputs("usage: shade [-qfv] list\n"
	      "       shade [-qf] get [TARGET...]\n"
	      "       shade [-qf] [-t MS] set|up|down PERCENT [TARGET...]\n"
	      "       shade [-qf] [-t MS] dim PERCENT [TARGET...]   (all by default)\n"
	      "       shade [-qf] [-t MS] restore [TARGET...]       (all by default)\n"
	      "TARGET: a name from shade list, kbd, displays or all\n",
	      stderr);
	exit(2);
}

static double
parse_percent(const char *s)
{
	char *end;
	double v;

	errno = 0;
	v = strtod(s, &end);
	if (*end == '%')
		end++;
	if (errno || end == s || *end || v < 0 || v > 100)
		die("bad percent: %s", s);
	return v;
}

int
main(int argc, char *argv[])
{
	static const char *cmds[] = {
		[CMD_LIST] = "list", [CMD_GET] = "get", [CMD_SET] = "set", [CMD_UP] = "up",
		[CMD_DOWN] = "down", [CMD_DIM] = "dim", [CMD_RESTORE] = "restore",
	};
	int sel[MAXDEVICES] = { 0 }, locks[MAXDEVICES];
	Plan plans[MAXDEVICES];
	int c, cmd, i, n, np, lock, ret = 0;
	double v = 0;
	long raw;

	while ((c = getopt(argc, argv, "qft:vh")) != -1) {
		switch (c) {
		case 'q': quiet = true; break;
		case 'f': fresh = true; break;
		case 't':
			fade_option = atoi(optarg);
			fade_option = fade_option < 0 ? 0 : fade_option > 5000 ? 5000 : fade_option;
			break;
		case 'v': puts("shade " VERSION); return 0;
		default:  usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc < 1)
		usage();
	for (cmd = 0; cmd < (int)LENGTH(cmds) && strcmp(argv[0], cmds[cmd]); cmd++)
		;
	if (cmd == (int)LENGTH(cmds))
		usage();
	argc--;
	argv++;

	config_load();
	if (!(ndevs = device_scan(devs, MAXDEVICES)))
		die("no backlight, keyboard light or external monitor found");

	if (cmd == CMD_SET || cmd == CMD_UP || cmd == CMD_DOWN || cmd == CMD_DIM) {
		if (argc < 1)
			usage();
		v = parse_percent(argv[0]);
		argc--;
		argv++;
	}
	if (cmd == CMD_LIST) {
		if (argc)
			usage();
		for (i = 0; i < ndevs; i++) {
			lock = device_lock(&devs[i]);
			if (device_get(&devs[i], &raw, fresh) == 0)
				printf("%-12s %-9s %3ld%%  %ld/%ld\n", devs[i].name, device_kind(&devs[i]),
				       lround(percent_of(&devs[i], raw)), raw, devs[i].max);
			else
				printf("%-12s %-9s   ?   (cannot read)\n", devs[i].name, device_kind(&devs[i]));
			if (lock >= 0)
				close(lock);
		}
		return 0;
	}

	n = select_targets(argc, argv, sel, cmd == CMD_DIM || cmd == CMD_RESTORE);
	for (i = 0; i < ndevs; i++)
		locks[i] = sel[i] ? device_lock(&devs[i]) : -1;
	for (i = np = 0; i < ndevs; i++) {
		if (!sel[i])
			continue;
		plans[np].d = &devs[i];
		plan(&plans[np], cmd, v);
		np++;
	}
	execute(plans, np);
	for (i = 0; i < ndevs; i++)
		if (locks[i] >= 0)
			close(locks[i]);

	for (i = 0; i < np; i++) {
		if (plans[i].result == -2)
			continue;       /* restore: nothing saved */
		if (plans[i].result < 0) {
			warn("%s: cannot %s", plans[i].d->name, cmds[cmd]);
			ret = 1;
			continue;
		}
		print(plans[i].d, plans[i].to, n > 1);
	}
	return ret;
}
