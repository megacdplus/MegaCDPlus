// SPDX-License-Identifier: MIT
#ifndef MCDPLUS_H
#define MCDPLUS_H
#include <genesis.h>

#define MCP_COLOR 1
#define MCP_VRAM  2
#define MCP_RAM   4
#define MCP_MD    8
#define MCP_CD    16
#define MCP_ZRAM  32
#define MCP_SUBRAM 64
#define MCP_RICOH 128
#define MCP_WORD 256
#define MCP_FAST_DMA 512
// 8-bit links are probed by collision. Palette banks and dither merging
// are inferred from that 1.4 feature, see GUIA.md.
#define MCP_SAT256 1024
#define MCP_SPR_BANK 2048
#define MCP_TILE_BANK 4096
#define MCP_DITHER 8192
#define MCP_SVP 16384
#define MCP_CLASSIC 32768 // MCD+ 1.6: 15-bit colors with 9-bit CRAM access
#define MCP_RGB(r,g,b) ((u16)(((r)&31)|(((g)&31)<<5)|((u16)((b)&31)<<10)))
#define MCP_B 0
#define MCP_SPR 64
#define MCP_A 128
#define MCP_WIN 192

// Call once before uploading assets. CD worker and high VRAM are opt-in.
u16 MCP_init(void);
u16 MCP_caps(void);
bool MCP_setMode(u16 colors); // 64,128,256 or 0 for standard CRAM
// MCD+ 1.6. The game (SGDK PAL_*, DMA, original code) keeps using Mega Drive 9-bit colors in
// CRAM, shown as 15-bit; MCP_* color functions still read and write 15 bits. Needs a 15-bit mode.
bool MCP_setClassic(bool on);
u16 MCP_fromMD(u16 color);
bool MCP_setColors(u16 first,const u16 *rgb,u16 count);
bool MCP_setColor(u16 index,u16 rgb);
bool MCP_setPalette(u16 palette,const u16 *rgb);
u16 MCP_getColor(u16 index);
bool MCP_getColors(u16 first,u16 *rgb,u16 count);
// Pass NULL for a fade to black. Blocking, call outside interrupts.
bool MCP_fade(u16 first,const u16 *target,u16 count,u16 frames);
void *MCP_alloc(u32 bytes);
void MCP_resetHeap(void);
u32 MCP_freeBytes(void);

// Absolute tile indices 2048..4095. Use TILE_INDEX_MASK for map/SAT.
VRAMRegion *MCP_tiles(void);
bool MCP_loadTiles(u16 index,const u32 *tiles,u16 count);
bool MCP_banks(bool planeA,bool planeB,bool sprites);
void MCP_releaseTiles(void);

// Immediate DMA to low VRAM. Standard DMA if acceleration is unavailable.
bool MCP_copyVRAM(u16 byteAddress,const void *source,u16 words);
// SAT is managed by the caller. Set the base before uploading all entries.
bool MCP_objects(bool sat256,bool spriteBanks,bool tileBanks);
bool MCP_spriteLink(u16 *sizeLink,u16 link,u16 bank);
bool MCP_tileBank(VDPPlane plane,u16 group,u16 bank);
bool MCP_planeBank(VDPPlane plane,u16 bank); // set all 32 groups
#define MCP_MERGE_B 1
#define MCP_MERGE_A 2
#define MCP_MERGE_SPR 4
#define MCP_MERGE_MESH 8 // MCD+ 1.6: see-through mesh. 1.5 ignores any mask with this bit.
bool MCP_merge(u16 layers);

// Requires "SVP+" at ROM offset $1C8, or MCP_svpUnlock() (MCD+ 1.5).
// While awake, windows cover $300000-$37FFFF and $390000-$3AFFFF: a larger ROM must
// call MCP_svpHide(TRUE) before reading its own data there.
bool MCP_svpUnlock(void);
bool MCP_svpHide(bool hide);
// Program in the private 4 MiB RAM: 32 banks of 128 KiB, entry at bank+$800.
bool MCP_svpLoad(u16 bank,const u16 *program,u16 words);
bool MCP_svpStartRAM(u16 bank,u16 speed);
// Page -1 restores shared DRAM.
bool MCP_svpMemory(u16 bank,bool upperROM,s16 page,bool lateDMA);
bool MCP_svpStart(u16 programBank,u16 speed);
bool MCP_svpStop(void);
bool MCP_svpSend(u16 value);
u16 MCP_svpRead(void);

bool MCP_play(u8 track,bool loop);
bool MCP_pause(void);
bool MCP_playing(void);

// Flat sub image at $200, up to 0x1fe00 bytes, initial SR $2700.
bool MCP_boot(const u16 *image,u32 words);
bool MCP_worker(void);
bool MCP_wordWrite(u32 offset,const u16 *src,u32 words);
bool MCP_wordRead(u32 offset,u16 *dst,u32 words);
bool MCP_exchange(void); // give Word RAM to sub, wait for return
bool MCP_pcm(const u8 *wave,u16 bytes,u16 step,u8 volume,u8 pan);
bool MCP_silence(void);
#endif
