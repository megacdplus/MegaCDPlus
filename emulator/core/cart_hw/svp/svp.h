/*
   basic, incomplete SSP160x (SSP1601?) interpreter
   with SVP memory controller emu

   (c) Copyright 2008, Grazvydas "notaz" Ignotas
   Free for non-commercial use.

   For commercial use, separate licencing terms must be obtained.

   Modified for Genesis Plus GX (Eke-Eke): added BIG ENDIAN support, fixed addr/code inversion
*/

#ifndef _SVP_H_
#define _SVP_H_

#include "shared.h"
#include "ssp16.h"

typedef struct {
  unsigned char iram_rom[0x20000]; /* IRAM (0-0x7ff) and program ROM (0x800-0x1ffff) */
  unsigned char dram[0x80000];  /* original: 128KB (mirrored), SVP Plus: 512KB */
  ssp1601_t ssp1601;
  unsigned char plus;           /* SVP Plus cartridge ("SVP+" at $1C8) */
  unsigned char running;        /* SVP Plus: 0 until software writes to $A15008 */
  unsigned char bank;           /* SVP Plus: 128KB ROM bank used as program memory */
  unsigned char speed;          /* SVP Plus: speed shift (1x, 2x, 4x) */
  unsigned short memcfg;        /* SVP Plus: $A1500A (RAM bank, ROM half, 68k window page) */
  unsigned char key;            /* SVP Plus: enabled by software ("SVP+" written to $A1500C), until reset */
} svp_t;

extern svp_t *svp;
#define SVP_RAM_SIZE 0x400000
extern unsigned char svp_ram[SVP_RAM_SIZE]; /* SVP Plus: 4 x 1MB of SVP own RAM */

extern void svp_init(void);
extern void svp_map(int base);
extern void svp_unmap(void);
extern void svp_remap(void);
extern void svp_unlock(void);
extern void svp_lock(void);
extern void svp_load_prog(void);
extern void svp_reset(void);
extern int svp_keep; /* state loading: reset does not disable SVP */
extern void svp_system_reset(void);
extern void svp_plus_start(unsigned int data);
extern void svp_plus_mem(unsigned int data);
extern void svp_run(int cycles);

#endif
