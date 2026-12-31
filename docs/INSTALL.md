# Installation

## MiSTer

1. Unzip `MegaCDPlus_MiSTer_1.7.zip` and copy its contents to the root of the SD card. It adds new files and replaces none of the official ones.
2. Add this to the end of `MiSTer.ini`, so that this core uses the patched main program:

   ```ini
   [MegaCDPlus]
   main=MiSTer_MCDPlus
   ```

3. Put your BIOS and games in `games/MegaCD`, as with the official Mega-CD core.
4. In the menu, open **_Console > MegaCDPlus**. Use that entry and not the `.rbf` file, so that your settings stay apart from the official core. Cartridges load with **Load Cartridge**, CDs with **Insert Disk**.

The included settings turn the extensions on, with the main 68000 at 11.9 MHz, the Mega-CD 68000 at 25 MHz and the CD drive at 4x. If an original game misbehaves, open **Hardware Extensions** and set the clocks and the CD speed back to **Original**.

To see how many colours a game shows, turn on **Audio & Video > Color Counter**.

Step 2 is only needed for music from cartridges (MD+), the faster CD drive and the colour counter. Without it the rest of the core works with the official main program.

## Emulator (RetroArch)

1. Install [RetroArch](https://www.retroarch.com/).
2. Copy `megacdplus_libretro.dll` (or `.so`) to RetroArch's `cores` folder and `megacdplus_libretro.info` to `info`.
3. For CD games, copy your BIOS files to `system`: `bios_CD_E.bin`, `bios_CD_U.bin`, `bios_CD_J.bin`.
4. Load the **MegaCDPlus** core and then the game.
5. The extensions start off. Use the included `MegaCDPlus.opt` to turn them on: copy it to `config/MegaCDPlus/MegaCDPlus.opt`, or change them in **Quick Menu > Core Options**.
6. To see how many colours a game shows, turn on **Core Options > Video > On-screen Colour Counter**.

## Technical demos

`MegaCDPlus_tech_demos_1.7.zip` holds our own demos. They are cartridges: load them like any other game, with the extensions turned on. Each one runs both on MiSTer and in the emulator. The list is in the `README.txt` inside.
