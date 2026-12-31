/***************************************************************************************
 *  Genesis Plus GX -- "MD+ext" optional hardware extensions
 *
 *  All extensions are OFF by default: emulation is then identical to upstream.
 *  Ports enable them by defining USE_MD_EXTENSIONS and adding the matching fields to
 *  their t_config structure (see libretro/osd.h); other ports get the constants below.
 *
 *  config.vram_128k   : 0= 64KB VRAM (retail), 1= 128KB VRAM (Teradrive / Sega dev systems)
 *                       still needs software to set bit 7 of VDP register #1
 *  config.dma_speed   : DMA bandwidth multiplier (1= original, 2, 4, 0= as fast as possible)
 *  config.ext_color   : 1= enable VDP register $1E (extended palette, see below)
 *  config.color_profile: 0= linear (upstream), 1= measured VDP DAC levels, 2= vivid
 *  config.ram_512k    : 1= 512KB Work-RAM at $F80000-$FFFFFF (no 64KB mirroring)
 *  config.zram_16k    : 1= 64KB Z80 RAM. $0000-$1FFF: page 0 (original RAM); $2000-$3FFF: one of
 *                       eight 8KB pages, selected by writing 0-7 to Z80 $61xx ($A061xx), 1 on reset
 *  config.svp_speed   : SVP speed (0= 1x, 1= 2x, 2= 4x), also selectable by SVP Plus software ($A15008)
 *  config.s68k_overclock: Mega-CD sub-68000 speed in % (100, 125, 150, 200)
 *  config.gfx_speed   : Mega-CD GFX ASIC speed in % (100, 150, 200, 400)
 *  config.cd_read_speed: Mega-CD data sector read multiplier (1, 2, 4; CDDA/PCM stay 1x)
 *
 *  VDP register $1E (homebrew extension, does not exist on real hardware)
 *    Must be written immediately after writing $A5 to VDP register $1F (unlock key), since
 *    some existing games write random data to unused registers: move.l #$9FA59E03,($C00004)
 *    bit 0 : 15-bit CRAM format 0BBBBBGGGGGRRRRR (32768 colors) instead of 9-bit format
 *    bit 1 : 128 CRAM entries. Entries 0-63 are used by planes, entries 64-127
 *            (CRAM addresses $80-$FF) by sprites (not available in shadow/highlight mode)
 *    bit 2 : 256 CRAM entries per layer (overrides bit 1).
 *            0-63 (CRAM $000-$07F): plane B and backdrop color
 *            64-127 (CRAM $080-$0FF): sprites
 *            128-191 (CRAM $100-$17F): plane A
 *            192-255 (CRAM $180-$1FF): window
 *            Shadow/highlight mode is supported with bit 2 enabled.
 *            Extra banks retain their contents when bits are cleared.
 ***************************************************************************************/
#ifndef _MD_PLUS_EXT_H_
#define _MD_PLUS_EXT_H_

#define WORK_RAM_SIZE     0x10000   /* standard Work-RAM size */
#define WORK_RAM_EXT_SIZE 0x80000
#define ZRAM_SIZE         0x2000    /* standard Z80 RAM size */
#define ZRAM_EXT_SIZE     0x10000

#ifdef USE_MD_EXTENSIONS
#define EXT_VRAM_128K     (config.vram_128k)
#define EXT_DMA_SPEED     (config.dma_speed)
#define EXT_COLOR         (config.ext_color)
#define EXT_COLOR_PROFILE (config.color_profile)
#define EXT_RAM_512K      (config.ram_512k)
#define EXT_ZRAM_16K      (config.zram_16k)
#define EXT_SVP_SPEED     (config.svp_speed)
#define EXT_S68K_OVERCLOCK (config.s68k_overclock)
#define EXT_GFX_SPEED     (config.gfx_speed)
#define EXT_CD_READ_SPEED (config.cd_read_speed)
#else
#define EXT_VRAM_128K     0
#define EXT_DMA_SPEED     1
#define EXT_COLOR         0
#define EXT_COLOR_PROFILE 0
#define EXT_RAM_512K      0
#define EXT_ZRAM_16K      0
#define EXT_SVP_SPEED     0
#define EXT_S68K_OVERCLOCK 100
#define EXT_GFX_SPEED     100
#define EXT_CD_READ_SPEED 1
#endif

#endif
