# shade

`shade` is a tool for controlling the brightness of everything on your computer,
such as a laptop panel's backlight, external monitors and the keyboard backlight.

`shade` is made for idle managers. `dim` lowers the brightness level, and `restore`
puts it back afterwards.

```
$ shade list
eDP-1        backlight  52%  9984/19200
HDMI-A-1     ddc        70%  70/100
kbd          leds       67%  2/3
```

## Devices

Devices are discovered automatically, so no additional configuration is needed.

Backlights and LEDs are written through sysfs, or through logind when sysfs is
not writable, so no root is needed. External monitors are written through
DDC/CI, which needs the `i2c-dev` module and read/write access to
`/dev/i2c-*` (a udev rule such as the one ddcutil ships, or an `i2c` group).

## Usage

```
shade list                       # every device, its level and raw value
shade get [TARGET...]            # percent; several targets print "name percent"
shade set 40 eDP-1               # percent, "40" or "40%"
shade up 5 HDMI-A-1
shade down 5 kbd                 # a step too small for a coarse device still moves it by one
shade dim 10                     # all devices: save once, lower to 10%
shade restore                    # all devices: back to before the first dim
```

TARGET is a name from `shade list`, a sysfs name, `kbd`, `displays`
(backlights and monitors) or `all`. Without one, `get`/`set`/`up`/`down` use
the first device (the panel) and `dim`/`restore` use all of them.

### Examples

For [hypridle](https://github.com/hyprwm/hypridle) a listener that dims the displays and
the keyboard backlight after 10 minutes:

```
listener {
    timeout = 600
    on-timeout = shade dim 10
    on-resume = shade restore
}
```

A brightness key for the focused monitor in
[Hyprland](https://github.com/hyprwm/Hyprland):

```lua
local m = hl.get_active_monitor()
hl.exec_cmd("shade up 5 " .. m.name)      -- prints the new percent, e.g. for an OSD
```

## Configuration

Optional, `$XDG_CONFIG_HOME/shade/config` (`~/.config/shade/config` when
`XDG_CONFIG_HOME` is unset). Sections are a device name (`eDP-1`,
`kbd`, a sysfs name) or a kind (`backlight`, `leds`, `ddc`); a device's own
section wins.

```ini
[eDP-1]
curve = 2        # perceptual steps: percent = 100 * (raw/max)^(1/curve)
min = 1          # up/down/set never go below this (backlights default to 1)

[backlight]
fade = 300       # ms dim and restore take (default 0: jump)

[kbd]
on_change = mlightctl sync    # run after shade changes it; gets SHADE_DEVICE, SHADE_PERCENT
```

Fades step about every 16 ms, all devices together. They only apply to
devices with at least 20 raw levels; monitors over DDC always get a
single write.

## State

In `$XDG_RUNTIME_DIR/shade/`, so it is gone after logout:

- `NAME.saved`: the level `restore` goes back to.
- `NAME.value`: a monitor's last level, so DDC is only read once per
  session; a level changed on the monitor's own menu needs `-f` once.
- `NAME.bus`: the i2c bus found for a monitor, with a hash of its EDID.
- `NAME.lock`: one command per device at a time.

## Build & install

```bash
make
sudo make install          # PREFIX=/usr/local
```

Needs `libsystemd` (sd-bus) and a C11 compiler.

## License

GPL-3.0-or-later, see LICENSE.
