TortOSXX for the Anbernic H700 handhelds
========================================

Games, music and audiobooks in one simple, fast system.


WHAT YOU NEED
-------------
- An Anbernic handheld with the H700 chip that runs BaseOS (see the list
  under MODELS, below).
- A microSD card (16 GB or more).
- A computer with a card reader.
- BaseOS 1.5.5, the image for your model (each model has its own):
  https://github.com/pvaibhav/BaseOS/releases


INSTALLING (just once)
----------------------
1. Flash the BaseOS 1.5.5 image for your model to the card, following
   the instructions on the BaseOS page (balenaEtcher works well). This
   erases the card.

2. Put the card in the handheld, switch it on and wait for the BaseOS
   screen. Then switch it off (hold POWER).

3. Put the card back in the computer and open the drive called BASEOS.

4. Copy EVERYTHING in this zip onto it, as it is: the TortOS, System,
   Roms, Bios, Saves, Music, Audiobooks and Licenses folders. If you are
   asked whether to replace files, say yes.

5. Copy your games into the right system's folder inside Roms. For
   example:
       Roms\SNES\Super Mario World.sfc
       Roms\Game Boy Advance\Pokemon Emerald.gba
   Zipped games are fine. Music goes in Music, audiobooks in Audiobooks.

6. Eject the card safely, put it in the handheld and switch it on.

The first time, TortOS adjusts three things in BaseOS. It only takes a few
seconds:
- the card shows up on Windows in USB mode;
- a short tap on POWER switches the device on;
- the boot screen shows the TortOS logo.
All of this takes effect the next time you switch on.


BUTTONS
-------
  A ............ open a system / start a game
  B ............ back
  Y ............ add to favorites
  X ............ game info
  MENU ......... TortOS menu (on the systems row) or the game menu
                 (in a game: save, load, display, quit...)
  MENU + R1 .... fast forward in a game (2x, 3x, 4x, then normal)
  SELECT ....... Muse, the music player
  START ........ Lore, the audiobook player
  POWER ........ switches off. In a game, the game is saved first, and
                 you are right back where you left off next time.
  MENU + Volume  brightness
  Volume ....... volume


COPYING GAMES OVER USB (without taking the card out)
----------------------------------------------------
1. Plug the cable into the computer.
2. Press MENU on the systems row and choose Tools > "USB Drive Mode".
3. The card shows up on the computer. Copy your files.
4. Eject the card on the computer, then tap POWER to switch off.


COMMON QUESTIONS
----------------
- A game doesn't show up: check it is in the right folder inside Roms.
- TurboGrafx-CD games need syscard3.pce in the Bios folder.
- Box art: connect to Wi-Fi (TortOS menu > Wi-Fi), then use "Box Art".
- Achievements (RetroAchievements): TortOS menu > Achievements.
- To play Game Boy without a bezel, delete its file from TortOS\bezels.
- TV (HDMI): on the models with an HDMI port, plugging in a TV moves the
  picture and sound to it, and unplugging brings them back. This has not
  been tried on a real TV yet.
- Updates: from 2.5.0 on, a new version shows up in TortOS menu > Tools >
  System Update when Wi-Fi is on. Coming from 2.4.0 or older, update by
  hand this once: copy this zip over the card as in step 4. Models
  without Wi-Fi always update that way.


MODELS
------
BaseOS has an image for each model: flash the one for your device.
TortOSXX supports these models and finds out which one it is running on
from what BaseOS tells it:

  RG35XX H, RG35XX Plus / 2024, RG35XX Pro, RG35XX SP, RG40XX H,
  RG40XX V, RG34XX, RG34XX SP, RG SP, RG CubeXX and RG28XX.

So far the package has only been tested on a real RG35XX H. On the other
models it was made from each one's specifications, but nobody has checked
it on the device yet. If something does not work on yours, please open
an issue on the project page and say which model it is.

What changes from one model to another:
- 720x480 screens (RG34XX, RG34XX SP, RG SP) and 720x720 (RG CubeXX):
  TortOS's menus fill the whole screen. Games keep their proper shape,
  with black bars where there is room left. Game bezels only show if
  there is one made for that screen (for example
  TortOS\bezels\GB-720x480.png). The RG CubeXX comes with bezels for
  GB, GBC, GBA, GG, NGP and NGPC (see TortOS\bezels\LEIA-ME.txt).
- The analog stick works as a d-pad on the models that have one.
- On the clamshells (RG35XX SP, RG34XX SP, RG SP), closing the lid does
  the same as POWER: the game is saved and the device switches off.
- RG28XX: it has no Wi-Fi or Bluetooth, so Wi-Fi, Bluetooth, Box Art and
  Achievements are not in the menu.
- Saves and settings stay in the same place on every model.


PUTTING BASEOS BACK AS IT WAS
-----------------------------
Create an empty file named UNDO inside TortOS\baseos and switch the device
on. BaseOS goes back to how it was (POWER button, USB mode and logo).
Your games and saves stay where they are.


PLEASE NOTE
-----------
- No games are included. Use your own.
- This package is free and MUST NOT BE SOLD, or bundled with a device that
  is sold: some emulators (Snes9x and Genesis Plus GX) allow
  non-commercial use only. The licenses are in the Licenses folder.
- TortOSXX is an unofficial port of TortOS by Eric Reinsmidt.
  Source code and news: https://github.com/mindspotgb/TortOSXX
