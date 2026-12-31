/*
   basic, incomplete SSP160x (SSP1601?) interpreter
   with SVP memory controller emu

   (c) Copyright 2008, Grazvydas "notaz" Ignotas
   Free for non-commercial use.

   For commercial use, separate licencing terms must be obtained.

   Modified for Genesis Plus GX (Eke-Eke): added BIG ENDIAN support, fixed addr/code inversion
*/

#include "shared.h"

svp_t *svp;
unsigned char svp_ram[SVP_RAM_SIZE];
static svp_t svp_data; /* not stored in cartridge ROM area: patched games can be larger than 2MB */

static void svp_write_dram(uint32 address, uint32 data)
{
  *(uint16 *)(svp->dram + (address & 0x1fffe)) = data;
  if (data)
  {
    if (address == 0x30fe06) svp->ssp1601.emu_status &= ~SSP_WAIT_30FE06;
    else if (address == 0x30fe08) svp->ssp1601.emu_status &= ~SSP_WAIT_30FE08;
  }
}

static uint32 svp_read_cell_1(uint32 address)
{
  address = (address & 0xe002) | ((address & 0x7c) << 6) | ((address & 0x1f80) >> 5);
  return *(uint16 *)(svp->dram + address);
}

static uint32 svp_read_cell_2(uint32 address)
{
  address = (address & 0xf002) | ((address & 0x3c) << 6) | ((address & 0xfc0) >> 4);
  return *(uint16 *)(svp->dram + address);
}

static uint32 svp_read_cell_byte(uint32 address)
{
  uint16 data = m68k.memory_map[address >> 16].read16(address);

  if (address & 0x01)
  {
    return (data & 0xff);
  }

  return (data >> 8);
}

/* 3420 clocks (53.69 MHz) per scanline, in 1/16. Costs are in ssp16.c */
#define SVP_LINEA (3420 * 16)

/* what was there before SVP windows (cartridge ROM, SRAM, CD backup RAM cartridge...) */
static cpu_memory_map svp_old[11];
static t_zbank_memory_map svp_old_z[11];
static int svp_old_base, svp_on;

void svp_unmap(void)
{
  int i;
  if (!svp_on) return;
  for (i=0; i<11; i++)
  {
    m68k.memory_map[svp_old_base + i] = svp_old[i];
    zbank_memory_map[svp_old_base + i].read  = svp_old_z[i].read;
    zbank_memory_map[svp_old_base + i].write = svp_old_z[i].write;
  }
  svp_on = 0;
}

void svp_remap(void)
{
  svp_map(((system_hw == SYSTEM_MCD) && !scd.cartridge.boot) ? 0x40 : 0x00);
}

/* base: $00 (cartridge) or $40 (data ROM cartridge, console booting from CD) */
void svp_map(int base)
{
  int i;

  svp_unmap();
  if (svp->memcfg & 0x2000) return; /* windows hidden */
  svp_old_base = base + 0x30;
  for (i=0; i<11; i++)
  {
    svp_old[i] = m68k.memory_map[svp_old_base + i];
    svp_old_z[i].read  = zbank_memory_map[svp_old_base + i].read;
    svp_old_z[i].write = zbank_memory_map[svp_old_base + i].write;
  }
  svp_on = 1;

  if (svp->plus && (svp->memcfg & 0x800))
  {
    /* $A1500A: 512KB page of the SVP own RAM */
    for (i=0; i<8; i++)
    {
      cpu_memory_map *m = &m68k.memory_map[base + 0x30 + i];
      m->base    = svp_ram + (((svp->memcfg >> 8) & 7) << 19) + (i << 16);
      m->read8   = NULL;
      m->read16  = NULL;
      m->write8  = NULL;
      m->write16 = NULL;
      zbank_memory_map[base + 0x30 + i].read   = NULL;
      zbank_memory_map[base + 0x30 + i].write  = NULL;
    }
    return;
  }

  if (svp->plus)
  {
    /* $300000-$37FFFF: 512KB */
    for (i=base+0x32; i<base+0x38; i++)
    {
      m68k.memory_map[i].base    = svp->dram + ((i & 7) << 16);
      m68k.memory_map[i].read8   = NULL;
      m68k.memory_map[i].read16  = NULL;
      m68k.memory_map[i].write8  = NULL;
      m68k.memory_map[i].write16 = NULL;
      zbank_memory_map[i].read   = NULL;
      zbank_memory_map[i].write  = NULL;
    }
  }

  m68k.memory_map[base+0x30].base    = svp->dram;
  m68k.memory_map[base+0x30].read8   = NULL;
  m68k.memory_map[base+0x30].read16  = NULL;
  m68k.memory_map[base+0x30].write8  = NULL;
  m68k.memory_map[base+0x30].write16 = svp_write_dram;
  zbank_memory_map[base+0x30].read   = NULL;
  zbank_memory_map[base+0x30].write  = NULL;

  m68k.memory_map[base+0x31].base    = svp->dram + 0x10000;
  m68k.memory_map[base+0x31].read8   = NULL;
  m68k.memory_map[base+0x31].read16  = NULL;
  m68k.memory_map[base+0x31].write8  = NULL;
  m68k.memory_map[base+0x31].write16 = NULL;
  zbank_memory_map[base+0x31].read   = NULL;
  zbank_memory_map[base+0x31].write  = NULL;

  m68k.memory_map[base+0x39].read8   = svp_read_cell_byte;
  m68k.memory_map[base+0x39].read16  = svp_read_cell_1;
  zbank_memory_map[base+0x39].read   = svp_read_cell_byte;
  m68k.memory_map[base+0x3a].read8   = svp_read_cell_byte;
  m68k.memory_map[base+0x3a].read16  = svp_read_cell_2;
  zbank_memory_map[base+0x3a].read   = svp_read_cell_byte;
}

void svp_init(void)
{
  svp = &svp_data;
  svp_on = 0;
  memset(svp, 0, sizeof(*svp));
  memset(svp_ram, 0, sizeof(svp_ram));

  /* SVP Plus: SVP added to a patched game */
  svp->plus = !memcmp(cart.rom + 0x1c8, "SVP+", 4) || !memcmp(cart.rom + 0x1c8, "VS+P", 4);

  svp_remap();
}

/* "SVP+" written to $A1500C: any cartridge or CD program can use SVP Plus until reset */
void svp_unlock(void)
{
  if (svp) return;
  svp = &svp_data;
  svp_on = 0;
  memset(svp, 0, sizeof(*svp));
  memset(svp_ram, 0, sizeof(svp_ram));
  svp->plus = svp->key = 1;
  svp_remap();
  svp_reset();
}

void svp_lock(void)
{
  if (!svp) return;
  svp_unmap();
  svp = NULL;
}

/* program ROM: 128KB bank of cartridge ROM, or of SVP own RAM ($A15008 bit 10) */
void svp_load_prog(void)
{
  uint8 *src = (svp->bank & 0x20) ? svp_ram : cart.rom;
  memcpy(svp->iram_rom + 0x800, src + ((svp->bank & 0x1f) << 17) + 0x800, 0x20000 - 0x800);
}

void svp_reset(void)
{
  svp->running = !svp->plus;
  svp->bank = 0;
  svp->speed = 0;
  svp->memcfg = 0;
  svp_remap();
  svp_load_prog();
  ssp1601_reset(&svp->ssp1601);
}

int svp_keep;
void svp_system_reset(void)
{
  if (svp->key && !svp_keep) svp_lock(); else svp_reset();
}

/* SVP Plus: write to $A15008                                             */
/* bits 0-4: 128KB ROM bank of SVP program, bits 8-9: speed (1x, 2x, 4x)  */
/* bit 10: program is in SVP own RAM (128KB bank of the 4MB), not in ROM   */
/* bit 15: run (SVP is restarted), 0= stop                                */
void svp_plus_start(unsigned int data)
{
  svp->bank = (data & 0x1f) | ((data >> 5) & 0x20);
  svp->speed = (data >> 8) & 3;
  if (svp->speed > 2) svp->speed = 2;
  svp->running = (data >> 15) & 1;
  if (svp->running)
  {
    svp_load_prog();
    ssp1601_reset(&svp->ssp1601);
  }
}

/* SVP Plus: write to $A1500A                                              */
/* bits 0-1: 1MB bank of own RAM (SVP $100000-$17FFFF, words)              */
/* bit 4: upper 2MB of ROM for SVP data reads                              */
/* bit 12: DMA one word late, as original SVP cartridge                    */
/* bit 13: hide the windows ($300000-$3AFFFF is cartridge again)           */
/* bit 11 + bits 8-10: 512KB page of own RAM seen by 68000 at $300000      */
void svp_plus_mem(unsigned int data)
{
  svp->memcfg = data & 0x3f13;
  svp_remap();
}

#ifdef SVP_CUENTA
#include <stdio.h>
#undef fprintf
unsigned svp_nop, svp_npm;
static unsigned short svp_ult, svp_c;
#endif

int svp_dma_rapida;
int svp_dma_fin; /* end of the last copy from 68000 bus to VDP */

void svp_run(int cycles)
{
  if (svp->running)
  {
    /* Same speed as the MiSTer core by default, for SVP Plus and for original  */
    /* SVP programs. User option: 2x or 4x more clocks per scanline.            */
    if (!mcycles_vdp) svp_dma_fin = 0; /* new frame */
    svp_dma = (svp_dma_fin > (int)mcycles_vdp) ? 1 + (svp_dma_rapida != 0) : 0;
    ssp1601_run(SVP_LINEA << EXT_SVP_SPEED);
#ifdef SVP_CUENTA
      { unsigned short *d=(unsigned short *)svp->dram; static unsigned a,b;
        if (d[0]!=svp_c) { svp_c=d[0]; a=svp_nop; b=svp_npm; }
        if (d[0x201]!=svp_ult) { svp_ult=d[0x201]; fprintf(stderr,"CUENTA %u op %u pm %u\n",svp_ult,svp_nop-a,svp_npm-b); } }
#endif
  }
}

