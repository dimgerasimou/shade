/* See LICENSE file for copyright and license details. */

#ifndef DDC_H
#define DDC_H

#define VCP_BRIGHTNESS 0x10

int ddcbus(const char *connector);
int ddcget(int bus, unsigned char vcp, long *cur, long *max);
int ddcset(int bus, unsigned char vcp, long val);

#endif
