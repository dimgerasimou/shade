/* See LICENSE file for copyright and license details. */

#pragma once

static constexpr unsigned char VCP_BRIGHTNESS = 0x10;

/*
 * Finds the i2c bus of the monitor on a DRM connector ("card1-HDMI-A-1").
 *
 * Returns the bus number, or -1.
 */
int ddc_find_bus(const char *connector);

/*
 * Reads or writes one VCP feature of the monitor on `bus` over DDC/CI.
 *
 * Returns 0, or -1 if the monitor does not answer.
 */
[[nodiscard]] int ddc_get(int bus, unsigned char vcp, long *cur, long *max);
[[nodiscard]] int ddc_set(int bus, unsigned char vcp, long val);
