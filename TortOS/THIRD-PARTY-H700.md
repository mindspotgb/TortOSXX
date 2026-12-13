# Third-party notices: the H700 port

This file adds to `THIRD-PARTY-LICENSES.md` what the port to the Anbernic
H700 handhelds (the RG35XX H and the other models BaseOS runs on) carries
beyond upstream TortOS. It goes on the card as
`Licenses/TortOS-h700.md`, beside `Licenses/TortOS.md`.

This is TortOSXX (https://github.com/mindspotgb/TortOSXX), an unofficial port
of TortOS (https://github.com/ericreinsmidt/TortOS) to BaseOS on the
Anbernic H700 handhelds. Like TortOS, the port's own code, scripts and
changes are licensed under the **GNU General Public License, version 3 or
later**. Diatom stays under the **Mozilla Public License 2.0**.

---

## Added libretro core

| Core | Systems | License | Source |
|------|---------|---------|--------|
| `snes9x_libretro.so` | SNES (the default core; `snes9x2010` stays as the alternative) | **Non-commercial** (Snes9x license) | Snes9x 1.63, https://github.com/libretro/snes9x at f79edacc82d318420d463403b02bd7f4c2582566 |

Snes9x may be copied and distributed in binary and source form **for
non-commercial purposes only**, without fee, with its license and copyright
notice on every copy. The full notice is on the card as
`Licenses/snes9x-LICENSE.txt`. Like `snes9x2010` and `genesis_plus_gx`, this
core means **a card that carries it cannot be sold or shipped with a device
that is sold.** A card without the SNES and Sega cores has no such
restriction.

Genesis Plus GX, already listed upstream, also requires that its copyright
notice and conditions be reproduced. They are on the card as
`Licenses/genesis_plus_gx-LICENSE.txt`.

---

## Runtime libraries on the card (`TortOS/lib/`)

BaseOS does not carry the libraries that plastron, upstream's system, carries,
so the port ships them. Each one is loaded as a shared library and can be
replaced by the user.

| Library | Version | License |
|---------|---------|---------|
| `libSDL2-2.0.so.0` | SDL 2.30.9 | zlib |
| `libSDL2_image-2.0.so.0` | SDL_image 2.8.2 | zlib |
| `libSDL2_ttf-2.0.so.0` | SDL_ttf 2.22.0, with the **FreeType** and **HarfBuzz** 8.1.1 it bundles built in | zlib; FreeType under the FreeType License (FTL); HarfBuzz under the MIT ("Old MIT") license |
| `libavcodec.so.60`, `libavfilter.so.9`, `libavformat.so.60`, `libavutil.so.58`, `libswresample.so.4` | FFmpeg 6.1.2 | **LGPL-2.1-or-later** (built without `--enable-gpl` or `--enable-nonfree`) |

SDL2 is built by `build/build-sdl2m.sh` from SDL 2.30.9 with a small patch
for the device's Mali display (`build/sdlpatch/`); SDL_image and SDL_ttf by
`build/build-sdl2-image.sh` and `build/build-sdl2-ttf.sh`, unmodified. The license texts of SDL,
FreeType and HarfBuzz are on the card in `Licenses/`.

FreeType credit, as its license requires: *Portions of this software are
copyright © The FreeType Project (www.freetype.org). All rights reserved.*

**FFmpeg** was built from unmodified FFmpeg source with this configuration:

```
--enable-cross-compile --arch=aarch64 --target-os=linux --cpu=cortex-a53
--enable-shared --disable-static --disable-programs --disable-doc
--disable-everything --disable-network --disable-avdevice --disable-swscale
--disable-postproc --disable-autodetect --enable-swresample --enable-avfilter
--enable-protocol=file
--enable-demuxer='mp3,flac,ogg,wav,mov,matroska,aac,aiff,ape,wv,asf,dsf'
--enable-parser='mpegaudio,flac,aac,vorbis,opus'
--enable-decoder='mp3,mp3float,flac,vorbis,opus,aac,aac_latm,alac,ape,wavpack,wmav1,wmav2,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_f32le,pcm_u8,mjpeg,png'
--enable-filter='abuffer,abuffersink,volume,aresample,aformat,atempo,anull'
```

The build script is `build/build-ff.sh` in this repository. The matching
source is https://ffmpeg.org/releases/ffmpeg-6.1.2.tar.xz, unmodified, and is
also attached to each binary release. The LGPL 2.1 text is on the card as `Licenses/LGPL-2.1.txt`.

---

## BaseOS changes (`TortOS/baseos/`)

BaseOS is not part of this card and none of its files are distributed here.
At its first start TortOS changes four things in an installed BaseOS 1.5.5
(see `TortOS/baseos/README.txt`): it edits two lines of `usb-gadget-adb` and
`frontend-session` and adds lines to `/etc/init.d/dev`, saving the originals
first. The installer, `usb-storage-power`, `power-on-tap` (with its source,
`power-on-tap.c`) and the boot logo (made from TortOS's own art) are part of
the port, GPL-3.0-or-later.

---

## Box art

TortOS ships no box art. When the player asks for it, the device downloads
covers from these services. The images belong to their publishers and
artists. Each player fetches them for personal use, under each service's own
terms:

- **libretro-thumbnails** (https://github.com/libretro-thumbnails), through
  GitHub, with the game lists of **libretro-database**
  (https://github.com/libretro/libretro-database).
- **Steam**: the store's public game images, as the last fallback.
- **ScreenScraper** (https://www.screenscraper.fr), when the player enters an
  account.

Covers that end up in a card's `.media` folders are the player's own
downloads. Don't redistribute them with a card image.

---

## Bezel overlays (`TortOS/bezels/`)

The GB, GBC, GBA, NGP and NGPC bezels are **Perfect Overlays** by mugwomp93
(https://github.com/mugwomp93/muOS_Customization), adapted from
1playerinsertcoin's Perfect DMG-EX, GBC and GBA overlays. They remain their
authors' work and are not covered by TortOS's license. They will be removed
if the authors ask.

The 720x720 bezels for the RG CubeXX (`<TAG>-720x720.png`) come from
mugwomp93's 720x720 overlays (https://github.com/mugwomp93/720x720_overlays,
commit a22b52a): `GBA_720x720.png` by mugwomp93, built on gonejack's RGB30
GBA overlay around 1playerinsertcoin's 3x grid, and 1playerinsertcoin's grids
`Perfect_GBC-720p(720x648)` (GB and GBC), `Perfect_GG-720p(720x648)` (GG) and
`Perfect_NGPC-720p(4x_integer)` (NGP and NGPC), unchanged. Same terms as
above.
