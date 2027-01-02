# MegaCDPlus (MCD+)

An enhanced Mega Drive / Genesis + Mega-CD / Sega CD, as a **MiSTer FPGA core** and a **libretro emulator core**. It runs the original games, and adds hardware that new games, demos and patches can switch on: more colours, more sprites, more memory and an SVP 3D chip available to any cartridge or CD.

Everything that changes palette, sprites, video modes or the SVP stays off until a program asks for it. Clock speeds, memory sizes and the CD drive speed are options in the menu.

**The core** turns a MiSTer (DE10-Nano) into a Mega Drive with a Mega-CD attached, both extended. It loads cartridges and CDs, keeps the original games working, and has room for the SVP chip next to the Mega-CD.

**The emulator** is a libretro core for RetroArch on PC, with the same extensions, so a game made for one runs on the other.

**[MCD+ Maker](#mcd-maker)** is a Windows program that turns your own Mega Drive games into MegaCDPlus games and creates new ones, with an AI that runs on your PC. **[Download MCD+ Maker 1.2](https://github.com/megacdplus/MegaCDPlus/releases/download/maker-v1.2/MCDPlus_Maker_1.2_Windows_x64.zip)** (9 MB).

## Download

**Core and emulator**, from the [1.7 release](https://github.com/megacdplus/MegaCDPlus/releases/tag/v1.7):

| File | For |
|---|---|
| `MegaCDPlus_MiSTer_1.7.zip` | MiSTer FPGA (DE10-Nano) |
| `MegaCDPlus_emulator_Windows_x64_1.7.zip` | RetroArch on Windows |
| `MegaCDPlus_emulator_Linux_1.7.zip` | RetroArch on Linux, x86_64 and arm64 (built, not tested yet) |
| `MegaCDPlus_tech_demos_1.7.zip` | Technical demos made by us, for both |

**MCD+ Maker**, from the [Maker 1.2 release](https://github.com/megacdplus/MegaCDPlus/releases/tag/maker-v1.2):

| File | For |
|---|---|
| [`MCDPlus_Maker_1.2_Windows_x64.zip`](https://github.com/megacdplus/MegaCDPlus/releases/download/maker-v1.2/MCDPlus_Maker_1.2_Windows_x64.zip) | Windows 10/11, 64-bit |
| [`MCDPlus_Maker_1.2_extras.zip`](https://github.com/megacdplus/MegaCDPlus/releases/download/maker-v1.2/MCDPlus_Maker_1.2_extras.zip) | Optional: NES and GBA cores and the MiSTer core |

**No games and no BIOS files are included**, only our technical demos. CD games need your own Mega-CD BIOS.

## MCD+ Maker

[![MCD+ Maker video](https://img.youtube.com/vi/YkL5dApK0uI/hqdefault.jpg)](https://youtu.be/YkL5dApK0uI)

*Video: how to use it.*

| | |
|---|---|
| More colours | Gives characters and backgrounds their own shades and blends dithering. In our tests: Castlevania Bloodlines 36 to 65 colours at once, Ristar 46 to 89, Ghouls 'n Ghosts 37 to 77 |
| Checked | Plays the game before and after in the built-in emulator and compares them |
| New games | Platform, top-down, shooter and into-the-screen games from your description |
| Private | The AI runs on your PC. Nothing is sent unless you choose to share how you did it |
| Languages | English and Spanish |

1. [Download the program](https://github.com/megacdplus/MegaCDPlus/releases/download/maker-v1.2/MCDPlus_Maker_1.2_Windows_x64.zip) and unzip it.
2. Open `MCD+ Maker.bat`.
3. In the **AI** tab, download the AI once (about 13 GB).

| AI requirements | Minimum | Recommended |
|---|---|---|
| Graphics card | **4 GB** of VRAM: NVIDIA, AMD or Intel with Vulkan | **8 GB** of VRAM or more: NVIDIA RTX or AMD Radeon RX |
| RAM | 16 GB | 32 GB |
| Free disk space | 16 GB | SSD with 20 GB |
| System | Windows 10, 64-bit | Windows 11, 64-bit |

Measured on an RTX 5070 with its memory limited: about 24 tokens per second with 4 GB, 31 with 6 GB and 42 with 8 GB. Without a graphics card it runs on the processor only: very slow, and 32 GB of RAM. Tested on NVIDIA RTX 5070 and AMD RX 9060 XT; Intel cards and older NVIDIA cards are not tested.

Nothing else to install: Microsoft Visual C++ is included. It works best on the first minutes of a game and cannot improve music by itself. The program is not signed, so Windows may show a warning. Improved games need MegaCDPlus 1.7 to show everything.

**En español:** MCD+ Maker transforma tus juegos de Mega Drive a MegaCDPlus y crea otros nuevos con una IA que funciona en tu PC, sin cuotas. [Descárgalo aquí](https://github.com/megacdplus/MegaCDPlus/releases/download/maker-v1.2/MCDPlus_Maker_1.2_Windows_x64.zip), descomprímelo y abre `MCD+ Maker.bat`. Para la IA: **mínimo** gráfica de 4 GB y 16 GB de RAM; **recomendado** 8 GB o más y 32 GB de RAM.

## What it adds

| Part | Original Mega Drive + Mega-CD | MegaCDPlus |
|---|---|---|
| Main 68000 | 7.67 MHz | up to 13.4 MHz (MiSTer) |
| Mega-CD 68000 | 12.5 MHz | up to 25 MHz |
| Mega-CD scaling and rotation chip | 1x | up to 2x (MiSTer) |
| CD drive | 1x | up to 4x |
| Main RAM | 64 KB | 512 KB |
| Z80 RAM | 8 KB | 64 KB |
| Video RAM | 64 KB | 128 KB |
| Mega-CD program RAM | 512 KB | + 1 MB |
| Colours to choose from | 512 | 32,768 |
| Palette | 64 entries | 256 entries, selectable per sprite, plane or tile group |
| Sprites on screen | 80 | 256 |
| Sprites per line | 20 | 40 with the raised limit, 60 in 256-sprite mode |
| SVP 3D chip | Virtua Racing only | any cartridge or CD, with 4 MB of its own RAM |
| Transparency | dot patterns | patterns can be blended with the background |
| Cartridge + SVP + Mega-CD together | no | yes |

A screen colour counter is included, off by default.

## Quick start

**MiSTer:** unzip to the root of the SD card, add these two lines to the end of `MiSTer.ini`, and open **_Console > MegaCDPlus**. Games and BIOS go in `games/MegaCD`.

```ini
[MegaCDPlus]
main=MiSTer_MCDPlus
```

**Emulator:** copy `megacdplus_libretro.dll` to RetroArch's `cores` folder and `megacdplus_libretro.info` to `info`, then load the **MegaCDPlus** core and a game.

Full instructions, BIOS names and settings: [installation](docs/INSTALL.md).

See it in action: [YouTube channel](https://www.youtube.com/@MEGACDPLUS).

## Repository

| Folder | Contents | Based on |
|---|---|---|
| [`core`](core) | MiSTer FPGA core (Quartus 17.0.2) | [MegaCD_MiSTer](https://github.com/MiSTer-devel/MegaCD_MiSTer) and SVP / MD+ parts of [MegaDrive_MiSTer](https://github.com/MiSTer-devel/MegaDrive_MiSTer) |
| [`main_mister`](main_mister) | Patch for the MiSTer main program: cartridge music, faster CD, colour counter | [Main_MiSTer](https://github.com/MiSTer-devel/Main_MiSTer) |
| [`emulator`](emulator) | libretro core | [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX) |
| [`sdk`](sdk) | Library to use the new hardware from [SGDK](https://github.com/Stephane-D/SGDK) | our own |
| [`docs`](docs) | [Installation](docs/INSTALL.md), [building](docs/BUILD.md), [hardware registers](docs/HARDWARE.md), [changes](docs/CHANGELOG.md) | |

## Known limits

- The MiSTer build is unofficial and is not supported by the MiSTer project. Please report problems here, not to them.
- CD reading does not always reach 4x on MiSTer.
- The Linux builds have been compiled but not run.
- Long play sessions have not been tested.

## Licences

This repository holds separate programs, each under its own licence:

- `core` and `main_mister`: GNU GPL v3 ([text](core/LICENSE)). Files that carry their own notice keep it.
- `emulator`: the Genesis Plus GX licence, which **forbids selling it or using it commercially** ([text](emulator/LICENSE.txt)).
- `sdk`: MIT ([text](sdk/LICENSE)).

## Credits

MegaCDPlus stands on other people's work: Sorgelig, Srg320 and the MiSTer-devel contributors; Jorge Cwik (FX68K); Jose Tejada (JT12, JT89); Eke-Eke, Charles MacDonald and everyone listed in the [Genesis Plus GX credits](emulator/wiki/Credits.md); Alexey Khokholov (Nuked cores); notaz (SVP emulation); Stephane Dallongeville (SGDK).

Mega Drive, Genesis, Mega-CD and Sega CD are trademarks of SEGA. This project is not affiliated with SEGA.
