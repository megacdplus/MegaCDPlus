# Hardware extensions

Most programs should use the [library](../sdk/mcdplus.h) instead of the registers.

## The key

VDP extensions are opened by writing `$A5` to VDP register `$1F` and, immediately after, the value to the extension register: `move.l #$9FA59E05,($C00004)`. Without the key nothing happens, because some original games write random data to unused registers.

| After `$9FA5` | Effect |
|---|---|
| `$9E0x`, `$9E15` | Colour mode, see below |
| `$99xx` | Palette bank of a group of 64 tiles: bit 7 plane B, bits 6-2 group, bits 1-0 bank |
| `$9A0x` | Bit 0: 256 sprites. Bit 1: palette bank per sprite. Bit 2: palette bank per tile group |
| `$980x` | Blend dot patterns. Bit 0: plane B. Bit 1: plane A. Bit 2: sprites. Bit 3: meshes, with whatever is behind them |
| `$9B01` / `$9B00` | Fast 68000 to VRAM copy, on / off |
| `$9C01` | 512 KB work RAM |
| `$9D01` | 64 KB Z80 RAM |

## Colour mode (`$9Exx`)

| Bit | Meaning |
|---|---|
| 0 | 15-bit colours, `0BBBBBGGGGGRRRRR` |
| 1 | 128 entries: 0-63 for planes, 64-127 for sprites |
| 2 | 256 entries, four banks of four palettes |
| 3 | Classic access: the game reads and writes 9-bit colours as always, but they are stored and shown in 15 bits (`$9E0D`). Meant for patching existing games |
| 4 | One byte per dot on planes A and B for tiles that use palette 3: 256 direct colours, dots two pixels wide (`$9E15`, with `$9A04`). A low nibble of 0 is transparent |

## 256 sprites

The sprite table takes 2 KB and must be aligned to 2 KB. In the size/link word, bits 7-0 are the link and bits 13-12 the palette bank.

## SVP

The SVP wakes up if the cartridge has the text `SVP+` at `$1C8`, or when the program writes `SVP+` to `$A1500C`. It goes back to sleep on reset.

| Address | Use |
|---|---|
| `$A15000` | Data register shared with the SVP (XST) |
| `$A15008` | Start: program bank and speed |
| `$A1500A` | Memory windows: private RAM page, upper half of the ROM, hide windows (bit 13) |
| `$A1500C` | Key |

While awake, its windows cover `$300000-$37FFFF` and `$390000-$3AFFFF`. A larger cartridge must hide them before reading its own data there.

## Mega-CD

| Extension | How to open it |
|---|---|
| 1 MB of extra program RAM | Write `$A55A` to `$FF8070` (sub 68000) |

A cartridge can use the whole Mega-CD in mode 1: its 68000, scaling chip, Word RAM and Ricoh sound chip.
