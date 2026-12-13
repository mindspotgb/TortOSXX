# TortOSXX

TortOS on the Anbernic H700 handhelds.

TortOSXX is an unofficial port of [TortOS](https://github.com/ericreinsmidt/TortOS),
Eric Reinsmidt's fast, focused firmware for games, music and audiobooks, to
the Anbernic handhelds built on the Allwinner H700 that run
[BaseOS](https://github.com/pvaibhav/BaseOS) 1.5.5.
All the credit for TortOS and its emulator, Diatom, goes to their author.
This repository holds what it takes to make them feel at home on this
handheld.

## From TortOS

What TortOS already does, and does here too:

- Games on NES, SNES, Genesis, Master System, Game Gear, Game Boy, Game Boy
  Color, Game Boy Advance, Neo Geo Pocket (Color) and TurboGrafx-16, run by
  Diatom, TortOS's own emulator.
- Shelves of systems and games in three layouts (horizontal, vertical,
  cubic), favorites and play time.
- Save slots, and straight back into your game when you switch the device
  on after POWER.
- Smooth, Scanlines, LCD grid and Dots filters.
- Muse, the music player, and Lore, the audiobook player.
- RetroAchievements.
- Box art.
- Over the Air: copying games and music from a browser over Wi-Fi.
- Bluetooth headphones.
- Themes.

## Only in TortOSXX

What this port adds for the H700 handhelds and BaseOS:

- Support for the H700 models listed below, with the screen, sticks, lid
  and radios of each (see Models).
- SNES on the current Snes9x by default, with Snes9x 2010 still available.
- The filters at a full 60 fps.
- Bezels for the handheld systems, and for the RG CubeXX's 720x720 screen.
- An 8:7 display mode on the RG CubeXX's square screen: SNES and NES with
  square pixels, bigger than Aspect.
- Color Correction for Game Boy Advance games, in the in-game menu: the
  colors as the GBA's own screen showed them.
- Fast-forward with MENU + R1.
- The left stick works as a d-pad.
- Muse opens from the in-game menu.
- The TortOS menu grouped into Audio, Theme, Tools and System.
- Box art from libretro's lists, alternate names and Steam.
- USB storage mode that Windows mounts (TortOS menu > Tools > USB Drive
  Mode). A short press on POWER switches the device off once you have
  ejected the card.
- A short tap on POWER switches the device on.
- The TortOS logo on the boot screen, in each model's size.
- HDMI on the models that have the port: the picture and sound move to a
  TV when the cable goes in, and back when it comes out, a game included.
  Not tried on a real TV yet.
- Updates over Wi-Fi from this repository's releases (TortOS menu > Tools >
  System Update), checked once a day. The release zip's SHA-256 is taken
  from GitHub and from the release notes, which must agree; a new version
  that never starts is replaced by the previous one at the next start.
  2.4.0-h700 and older look for updates elsewhere, so going from those to
  2.5.0-h700 is done by hand, once.
- Online services see the name TortOSXX.

## Models

BaseOS has its own image for each model: flash the one made for your
device. TortOS reads which model it is on from BaseOS (`BASEOS_TARGET`)
and adapts to it:

| Model | Screen | Analog sticks | Clamshell (lid) | Wi-Fi / Bluetooth |
|---|---|---|---|---|
| RG35XX H | 640x480 | left and right | no | yes |
| RG35XX Plus / 2024 | 640x480 | none | no | yes |
| RG35XX Pro | 640x480 | left and right | no | yes |
| RG35XX SP | 640x480 | none | yes | yes |
| RG40XX H | 640x480 | left and right | no | yes |
| RG40XX V | 640x480 | left | no | yes |
| RG34XX | 720x480 | none | no | yes |
| RG34XX SP | 720x480 | left and right | yes | yes |
| RG SP | 720x480 | none | yes | yes |
| RG CubeXX | 720x720 | left and right | no | yes |
| RG28XX | 640x480, panel turned a quarter round | none | no | no |

- Screen: the menus fill the 720x480 and 720x720 screens; games keep their
  shape, with bars.
- Analog sticks: the left one also works as a d-pad.
- Lid: closing it works as a short press on POWER.
- No Wi-Fi or Bluetooth: everything that needs them is hidden from the
  menus, and updates are done by hand.
- HDMI is found when the cable goes in, on any model with the port.

Buttons, sticks and the USB cable are read the same way on every model,
from whichever input device and USB controller has them.
The same list, as TortOS uses it, is in [`TortOS/src/device/h700.h`](TortOS/src/device/h700.h).

The RG35XX H is the only one I have tested on. The others are made from
their specifications and have not been tried on the device yet.

## Installing

1. Flash the [BaseOS 1.5.5](https://github.com/pvaibhav/BaseOS/releases)
   image for your model to the card and boot it once.
2. Unzip the [latest release](https://github.com/mindspotgb/TortOSXX/releases/latest)
   onto the card's BASEOS drive.
3. Put the card back and switch the device on.

The zip has step-by-step instructions in English and Portuguese.

On its first start, TortOS adjusts a few things in BaseOS: the USB id, the
POWER button timing and the boot logo. It backs up the originals first, and
you can undo it at any time. See
[`TortOS/sd/h700/baseos/README.txt`](TortOS/sd/h700/baseos/README.txt).

## What's in here

| Folder | What it is |
|--------|------------|
| `TortOS/` | The launcher, with the H700 device layer (`src/device/h700.c`, `src/device/h700.h`) and card scripts (`sd/h700/`) |
| `diatom/` | The emulator, with its H700 port (`port/h700.c`, `port/h700.h`) |
| `build/` | The scripts I build the binaries and libraries with, cross-compiled for aarch64 in an Ubuntu 22.04 container (`build/Dockerfile`, `build/build-all.sh`), and the card's zip (`build/package.sh`) |

## License

TortOS and this port are licensed under the GNU GPL, version 3 or later
([`LICENSE`](LICENSE)). Diatom is under the Mozilla Public License 2.0
([`diatom/LICENSE`](diatom/LICENSE)). Everything else keeps its own license:
see [`TortOS/THIRD-PARTY-LICENSES.md`](TortOS/THIRD-PARTY-LICENSES.md) and
[`TortOS/THIRD-PARTY-H700.md`](TortOS/THIRD-PARTY-H700.md).

The Snes9x, Snes9x 2010 and Genesis Plus GX cores are licensed for
non-commercial use only. A card that carries them must not be sold or
bundled with a device that is sold.

No games, BIOS files or box art are included. Use your own.
