# Lumen

![Lumen](docs/screenshot.png)

Lumen controls RGB lighting on Ubuntu from one small app: a motherboard LED
strip, a Logitech keyboard, and a Logitech microphone. It also shows the
battery of wireless devices such as a Logitech mouse, and warns before it runs
out. It has a window and a command line. The lights can follow Ubuntu's
accent color: pick another one in Settings and they change with it. They come
back by themselves after login and after suspend.

It's C++ and Qt Quick, one binary, keyboard first, and installs as a Debian
package, so it shows up in the app grid.

## Contents

- [Supported hardware](#supported-hardware)
- [Features](#features)
- [Install](#install)
- [Using the window](#using-the-window)
- [Using the command line](#using-the-command-line)
- [Effects](#effects)
- [Following the accent color](#following-the-accent-color)
- [After login and suspend](#after-login-and-suspend)
- [Mouse battery](#mouse-battery)
- [How it works](#how-it-works)
- [Files](#files)
- [Troubleshooting](#troubleshooting)
- [Development](#development)
- [Credits and license](#credits-and-license)

## Supported hardware

| Device | USB ID | How Lumen reaches it |
| --- | --- | --- |
| Gigabyte RGB Fusion 2.0 controller (Z790 AORUS boards and others) | `048d:5702` | [liquidctl](https://github.com/liquidctl/liquidctl) |
| Logitech G515 RAPID TKL keyboard | `046d:c363` | HID++ 2.0, feature RGB EFFECTS (`0x8071`) |
| Logitech Yeti Orb microphone | `046d:0ad5` | HID++ 2.0, feature RGB EFFECTS (`0x8071`) |

Lumen talks to these devices and nothing else. A device that isn't plugged in
is skipped: it shows as "not connected" and keeps its saved settings for when
it comes back.

Other Logitech devices that offer RGB EFFECTS (`0x8071`) speak the same
protocol and should need only a new entry in the device list (see
[Adding a device](#adding-a-device)). Mice without lighting, such as the PRO X
Superlight 2, have nothing to control.

## Features

- **Every light from one place**, or each device on its own. Each device keeps
  its own saved state, so the keyboard can pulse while the strip stays static.
- **Effects:** static, pulse, flash, double flash, color cycle, wave and
  ripple. A device that lacks the chosen effect shows the nearest one it has.
- **On and off** for any device, keeping the last setting for when it's turned
  back on.
- **Color** from a hue strip, Ubuntu's accent colors, a hex value, or a name
  like `teal`.
- **Speed and brightness** for every device.
- **Follow the accent color** set in Settings › Appearance, and change with it.
- **Restore after login and suspend**, since the devices forget their colors
  when power is lost.
- **Keyboard driven:** every control has a shortcut, and `?` lists them.
- **Mouse battery** in the window, with a notification when it's low.
- **Scriptable:** every command takes `--json` and exits 1 with the reason on
  stderr when something fails.
- **No root:** udev rules give the logged-in user access to the devices.

## Install

Lumen is built and tested on Ubuntu 26.04 LTS with GNOME. Other recent
releases with Qt 6.6 or newer should work.

### 1. Build and install

```sh
sudo apt install qt6-base-dev qt6-declarative-dev   # to build
git clone https://github.com/orhunakkan/ubuntu-lumen.git
cd ubuntu-lumen
bin/install
```

`bin/install` builds a `.deb` and installs it with `apt`, which also pulls in
what Lumen needs to run: the Qt Quick modules, `liquidctl`, `libnotify-bin`
and `libglib2.0-bin`.

Lumen now appears in the app grid, and `lumen` is on your `PATH`.

The package brings two udev rules, so nothing runs as root:

- **liquidctl's** (`71-liquidctl.rules`) gives the logged-in user the
  motherboard controller.
- **Lumen's own** (`70-lumen.rules`) gives the logged-in user the HID++
  interfaces of the G515 and the Yeti Orb. Solaar isn't needed.

Installing applies both to the devices already plugged in.

### 2. Keep the lights in sync

```sh
lumen sync on
```

This turns on a user service, `lumen-sync.service`. It puts the lighting
back at login and after suspend, and recolors the lights that follow the
accent color when you pick another one. `lumen sync off` turns it off. See
[After login and suspend](#after-login-and-suspend).

### 3. Battery alerts (optional)

```sh
lumen battery alerts on   # notify when the mouse battery is low
```

See [Mouse battery](#mouse-battery).

### Uninstall

```sh
lumen sync off
lumen battery alerts off
sudo apt remove lumen
```

Your settings stay in `~/.config/lumen/`.

## Using the window

Open it from the app grid, or with `lumen open`.

- **Device tabs** (All, Motherboard, Keyboard, Microphone) choose which lights
  the controls change. All changes every device at once and shows the
  motherboard's settings. A tab for a device that isn't plugged in is dimmed,
  but can still be set up for later.
- **The power switch** turns the chosen lights on or off.
- **The preview** shows the color at its brightness, moving the way the effect
  moves.
- **Follow accent color** uses Ubuntu's accent color, shown in the dot beside
  it.
- **Color:** click or drag on the hue strip, click one of Ubuntu's accent
  colors or white, or type a hex value and press Enter. Picking a color turns
  Follow accent color off.
- **Effect, speed and brightness** apply right away. Dragging a slider or the
  hue strip updates the lights as you move.

If a device or tool is missing, or a write fails, a red banner says what went
wrong.

### Shortcuts

| Key | Action |
| --- | --- |
| Space | Turn the lights on or off |
| A | Follow the accent color |
| `[` `]` | Previous or next device |
| 1 – 7 | Pick an effect, in the order shown |
| ← → | Brightness down or up |
| ↓ ↑ | Slower or faster |
| ? | Show or hide shortcuts |
| Q, Esc | Quit |

## Using the command line

```text
lumen <command> [--device board|keyboard|mic] [options]
```

| Command | What it does |
| --- | --- |
| `lumen open` | Open the window |
| `lumen status` | Show what each device is set to, and whether it's connected |
| `lumen on` / `off` / `toggle` | Turn the lights on (as last set) or off |
| `lumen color ff5500` | A static color, as hex (`ff5500`, `#ff5500`) or a name (`teal`) |
| `lumen mode pulse` | Pick an effect (see [Effects](#effects)) |
| `lumen mode pulse --speed faster` | An effect and its speed together |
| `lumen speed slower` | `slowest`, `slower`, `normal`, `faster`, `fastest`, `ludicrous` |
| `lumen brightness 40` | Dim the lights, 0–100 |
| `lumen accent on` / `off` | Follow Ubuntu's accent color, or keep your own |
| `lumen apply` | Put the saved state back on the devices |
| `lumen apply --init` | The same, initializing the motherboard controller first |
| `lumen release` | Hand Logitech lighting back to the device firmware |
| `lumen sync on` / `off` | Restore the lights after login and suspend, and follow accent changes |
| `lumen battery` | Show wireless device batteries |
| `lumen battery check` | Notify if a battery just went low (what the alert timer runs) |
| `lumen battery alerts on` / `off` | Turn low-battery notifications on or off |
| `lumen help` | Show usage |

**Choosing devices.** Without `--device`, a command changes every device.
`--device` takes `board`, `keyboard` or `mic` (also `motherboard`, `strip`,
`kb`, `microphone`, `yeti`). Give several with commas or by repeating the
flag:

```sh
lumen off --device mic
lumen mode wave --device keyboard
lumen color teal --device board,mic
```

**Options.** `--json` prints machine-readable output, and `--quiet` prints
nothing. On failure, every command exits 1 with the reason on stderr; bad
input is rejected before anything is saved.

```console
$ lumen status
Motherboard: fixed #0073e5 (accent), brightness 100%
Keyboard:    pulse (for flash) #0073e5, speed normal, brightness 100%
Microphone:  not connected

$ lumen status --json --device keyboard
{"devices":{"keyboard":{"brightness":100,"color":"#0073e5","connected":true,"effectiveMode":"pulse","followTheme":true,"mode":"flash","on":true,"speed":"normal"}},"ok":true,"themeColor":"#0073e5"}
```

**Keyboard shortcuts.** Commands work well as GNOME custom shortcuts: in
Settings › Keyboard › View and Customize Shortcuts › Custom Shortcuts, add one
with the command `lumen toggle --quiet` and a key such as Super+Ctrl+L.

## Effects

| Effect | Motherboard | Keyboard | Microphone |
| --- | --- | --- | --- |
| `fixed` (static) | ✓ | ✓ | ✓ |
| `pulse` (breathing) | ✓ | ✓ | ✓ |
| `flash` | ✓ | pulse | pulse |
| `double-flash` | ✓ | pulse | pulse |
| `color-cycle` | ✓ | ✓ | ✓ |
| `wave` | color cycle | ✓ | color cycle |
| `ripple` (reacts to typing) | static | ✓ | static |

Where a device lacks an effect, it shows the one in the table, and
`lumen status` says so: `pulse (for flash)`. The chosen effect is still
saved, so picking it on All doesn't lose it on the devices that have it.

- **Speed** maps to each device's own timing, so a shared speed looks alike
  everywhere.
- **Brightness** scales the color for effects that show one. Color cycle and
  wave have no color, so on the Logitech devices brightness sets their
  intensity, and on the motherboard it has no effect.
- **Picking a color** while color cycle or wave is running switches to static.

Mode names are forgiving: `static`, `solid`, `breathing`, `cycle` and
`rainbow` work too.

## Following the accent color

While Follow accent color is on, a device shows Ubuntu's accent color, the
one picked in Settings › Appearance (`org.gnome.desktop.interface
accent-color`), in the shade Ubuntu's Yaru theme gives it:

| Accent | Color | Accent | Color |
| --- | --- | --- | --- |
| Red | `#da3450` | Blue | `#0073e5` |
| Orange (default) | `#e95420` | Purple | `#7764d8` |
| Yellow | `#a86800` | Pink | `#b34cb3` |
| Green | `#4b8501` | Brown | `#927050` |
| Teal | `#308280` | Slate | `#657b69` |

When you pick another accent, `lumen sync` recolors every device that is on
and following the accent, with an effect that shows a color. Lights you
turned off stay off, and devices with their own color are left alone.

The window follows the accent too: its controls take the accent color live,
and the swatches under Color are Ubuntu's ten accents.

## After login and suspend

The devices lose their lighting when they lose power, and fall back to their
own default lighting. Suspend does the same to the motherboard controller: it
wakes on its own default lighting and quietly ignores writes until it's
initialized again.

`lumen sync on` enables a user service, `lumen-sync.service`, that starts with
the desktop session and:

- runs `lumen apply --init` at login, which initializes the motherboard
  controller and puts every device's saved state back;
- watches logind's `PrepareForSleep` signal and does the same when the
  machine wakes;
- watches the accent color and runs `lumen apply --if-following` when it
  changes.

Expect the default lighting for a few seconds after login and after waking.

A device that's unplugged and plugged back in also returns to its own lighting
until the next `lumen apply` or change from Lumen.

## Mouse battery

Logitech's kernel driver reports the battery of each paired wireless device
in `/sys/class/power_supply/hidpp_battery_N`. Lumen reads that, so it needs
no access to the device and sends it nothing. Any device with a battery shows
up: today a PRO X Superlight 2 mouse, tomorrow a wireless keyboard or headset.
A laptop's own battery is left to GNOME.

```console
$ lumen battery
Logitech PRO X 2: 54%, discharging
```

**In the window**, a card at the top shows each device's charge as a bar,
refreshed every 30 seconds:

| Level | Bar | Says |
| --- | --- | --- |
| Above 20% | Accent color | On battery |
| 20% and below | Amber | Charge it soon |
| 10% and below | Red | Charge it now |
| Charging | Accent color | Charging |
| Asleep or off | Empty | Not connected |

**Notifications.** `lumen battery alerts on` enables a systemd user timer
(`lumen-battery.timer`, shipped with the package) that runs
`lumen battery check` two minutes after login and every five minutes after
that. It sends a desktop notification once when a battery drops to 15%, and a
critical one at 5%. Charging the device resets it, so the next drop is
announced again. What's been announced is kept in
`~/.local/state/lumen/battery-alerts.json`.

The kernel updates the level whenever the device reports it, which a
sleeping mouse doesn't do; the last known level stays until it wakes.

## How it works

```text
            ┌───────────── lumen ─────────────┐
 window ───▶│ Lighting: saved state per device │──▶ liquidctl ──▶ RGB Fusion 2.0 (USB HID)
 CLI ──────▶│ ~/.config/lumen/state.json       │
 sync ─────▶│                                  │──▶ HidppLight ─▶ /dev/hidrawN ─▶ G515, Yeti Orb
            └──────────────────────────────────┘
```

**State first.** Every change is saved before it's applied, atomically (write
beside the file, then rename). The window, the CLI and `lumen sync` all read
the same file, and an open window updates when the CLI changes it.

### Motherboard

Lumen runs liquidctl:

```sh
liquidctl --match "RGB Fusion" set sync color fixed ff5500
liquidctl --match "RGB Fusion" set sync color pulse ff5500 --speed faster
liquidctl --match "RGB Fusion" set sync color off
```

`--match "RGB Fusion"` keeps it from touching other liquidctl devices, such as
an AIO cooler. The `sync` channel sets every header at once. The controller
ignores its brightness byte, so Lumen scales the color instead. If a write
fails, Lumen runs `liquidctl initialize` and tries once more, since the
controller needs it after a cold boot. In the window, writes are coalesced so
dragging sends a handful of updates rather than one per pixel.

### Logitech devices (HID++ 2.0)

Lumen writes HID++ 2.0 long reports (report ID `0x11`, 20 bytes, device index
`0xff`) to the device's HID++ interface. It finds that interface through sysfs:
a `hidraw` node whose HID name matches the device, and whose report descriptor
declares report `0x11` on a vendor usage page (`0xFF00` on the G515, `0xFF43`
on the Yeti Orb).

It uses one feature, **RGB EFFECTS (`0x8071`)**:

| Function | Use |
| --- | --- |
| `0` getInfo | Count zones (`ff ff 00`), then each zone's effects (`zone ff 00`, `zone effect 00`) |
| `1` setEffect | `[zone, effect index, 10 parameter bytes, 0x01]` for every zone |
| `5` setSWControl | Claim (`01 03 04`) or release (`01 00 00`) software control |

Each effect lays out its ten parameter bytes differently; periods are
big-endian milliseconds:

| Effect | ID | Parameters |
| --- | --- | --- |
| Disabled | `0x00` | none |
| Static | `0x01` | color at 0 |
| Breathe | `0x0A` | color at 0, period at 3, intensity at 6 |
| Cycle | `0x03` | period at 5, intensity at 7 (Yeti Orb) |
| Cycle | `0x15` | saturation at 1, period at 6, intensity at 8 (G515) |
| Wave | `0x16` | saturation at 1, period at 6, intensity at 8, direction at 9 |
| Ripple | `0x17` | color at 0, saturation at 3, period at 6 |

The two devices differ:

- **Yeti Orb:** four zones around its ring, each offering Disabled, Static,
  Breathe and Cycle. It takes effect writes as is.
- **G515 RAPID TKL:** one zone with Disabled, Static, Breathe, Cycle, Wave and
  Ripple. It refuses effect writes (HID++ error 5) until software control is
  claimed, so Lumen claims it once and retries.

**What Lumen leaves alone on the keyboard.** Claiming software control goes
through the RGB EFFECTS feature only. Solaar also switches the keyboard's
PROFILE MANAGEMENT (`0x8101`) to turn off its idle dimming; Lumen doesn't, so
the profiles that hold actuation points and rapid trigger stay untouched.
`lumen release` hands lighting back to the firmware.

## Files

| Path | What it is |
| --- | --- |
| `~/.config/lumen/state.json` | Saved state, one entry per device |
| `~/.local/state/lumen/battery-alerts.json` | Which low-battery alerts were sent |
| `/usr/bin/lumen` | The app |
| `/usr/share/applications/lumen.desktop` | App grid entry |
| `/usr/lib/systemd/user/lumen-sync.service`, `/usr/lib/lumen/lumen-sync` | Restores the lights and follows the accent (`lumen sync on`) |
| `/usr/lib/systemd/user/lumen-battery.{service,timer}` | The alert timer (`lumen battery alerts on`) |
| `/usr/lib/udev/rules.d/70-lumen.rules` | Gives the logged-in user the Logitech devices |

The state file looks like this; `followTheme` is Follow accent color. Version
0.1 saved a single flat object for the motherboard; Lumen reads that too and
starts every device from it.

```json
{
    "devices": {
        "board":    { "on": true, "mode": "fixed", "color": "#ff5500", "speed": "normal", "brightness": 100, "followTheme": false },
        "keyboard": { "on": true, "mode": "wave",  "color": "#ff5500", "speed": "faster", "brightness": 80,  "followTheme": false },
        "mic":      { "on": false, "mode": "pulse", "color": "#ff5500", "speed": "slower", "brightness": 100, "followTheme": true }
    }
}
```

## Troubleshooting

**"liquidctl isn't installed"**: install it with `sudo apt install liquidctl`.

**"No Gigabyte RGB Fusion controller was found on USB"**: check that
`liquidctl list` shows "Gigabyte RGB Fusion 2.0 5702 Controller". Other
Gigabyte boards may use a different controller (`8297`), which liquidctl also
supports but Lumen hasn't been tested with.

**"No permission…"**: the udev rule hasn't applied to the device yet. Unplug
and replug it, or apply the rules right away:

```sh
sudo udevadm trigger --subsystem-match=hidraw --action=change
sudo udevadm trigger --subsystem-match=usb --attr-match=idVendor=048d
```

`ls -l /dev/hidraw*` should show `crw-rw----+` for the devices (the `+` is
the user's access).

**A Logitech device shows "not connected"**: Lumen looks for its HID name
(`G515`, `Yeti Orb`). Check that it's in
`grep HID_NAME /sys/class/hidraw/*/device/uevent`.

**Lights are back to default after login, sleep or replugging**: run
`lumen apply --init`. A device that loses power forgets its lighting. After
login and suspend this should happen by itself; check that
`systemctl --user status lumen-sync.service` is active, and run
`lumen sync on` if it isn't. `journalctl --user -u lumen-sync` shows what it
did.

**The lights don't follow the accent color**: check that Follow accent color
is on (`lumen status` says `(accent)`) and that `lumen sync` is on.

**The keyboard backlight doesn't dim when idle**: under software control, the
keyboard's own idle dimming is off. `lumen release` restores it, and the
firmware's lighting with it.

**Something else**: `lumen status --json` shows each device's saved state and
connection, and every failure prints its reason on stderr.

## Development

```sh
bin/build    # qmake6 + make into build/lumen
bin/test     # Qt Test, offscreen
bin/package  # build/lumen_<version>_<arch>.deb
bin/install  # bin/package, then sudo apt install it
```

Building needs `qt6-base-dev`, `qt6-declarative-dev`, `g++`, `make` and
`dpkg-dev`. The version lives in `lumen.pro`.

The tests run offscreen against a fake `liquidctl` script, a fake `gsettings`,
a fake `notify-send`, and fake sysfs trees (`LUMEN_HIDRAW_ROOT`,
`LUMEN_POWER_SUPPLY_ROOT`), so they never touch real devices or your desktop
settings. They cover state, migration, effect fallbacks, liquidctl arguments
and retries, HID++ descriptor matching and parameter layouts, batteries and
alerts, the CLI, the accent color and the translator.

### Layout

```text
lumen.pro             qmake project
bin/                  build, test, package, install
src/main.cpp          `lumen open` starts the window; anything else is a command
src/cli.{h,cpp}       the command line and the hook scripts
src/lighting.{h,cpp}  device catalog, saved state, applying it to each device
src/hidpp.{h,cpp}     HID++ 2.0 and RGB EFFECTS (0x8071) over hidraw
src/battery.{h,cpp}   wireless device batteries from /sys/class/power_supply
src/theme.{h,cpp}     follows Ubuntu's accent color through gsettings
src/translator.{h,cpp} follows the system language
src/*.qml             the window
src/i18n/             translations (English only so far; strings use qsTr)
tests/                Qt Test suite
packaging/            .desktop entry, icon, udev rule, systemd user units, postinst
```

C++ owns the state and every write to a device; QML owns layout and keys.

### Adding a device

For a Logitech device with RGB EFFECTS (`0x8071`), in `src/lighting.cpp`:

1. Add an id to `kDevices`, and its HID name to `kHidNames`.
2. Give it a name in `deviceName()` and its effects in `deviceModes()`.
3. Add it to `isLogitech()` in `src/lighting.h`.
4. Add its USB product ID to `packaging/70-lumen.rules`.

To see what a device offers, `solaar show` (`sudo apt install solaar`) lists
its HID++ features, if Solaar recognizes the device.

## Credits and license

MIT; see [LICENSE](LICENSE).

- The HID++ protocol details come from [Solaar](https://github.com/pwr-Solaar/Solaar),
  used as a reference only. No Solaar code is included.
- [liquidctl](https://github.com/liquidctl/liquidctl) drives the motherboard
  controller.
- Theme watching, language following, the translation catalogs and their
  plural rules, and the project layout follow Omacut and Monologue,
  Copyright (c) David Heinemeier Hansson, under the MIT license.
