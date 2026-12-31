/* Mode 5 sidecar. Retain the indices before priority merging. Never alter
 * linebuf, the VDP test register, palette lookup or the LCD history. */
#if defined(__LIBRETRO__) && defined(FRONTEND_SUPPORTS_RGB565)
#include "blend.h"
int blend_mode, blend_strong, blend_debug;
#ifdef BLEND_TRACE
__declspec(dllexport) unsigned blend_machine(void) { return (system_hw<<8) | ext_pal; }
/* Test builds only: four-pixel tile phase for the legacy Adaptive model. */
__declspec(dllexport) unsigned char blend_phase[576][2];
__declspec(dllexport)
#endif
blend_raw blend_rows[576][320];

static void blend_capture(int raw, int row, int start)
{
  int x, w = bitmap.viewport.w;
  blend_raw *out;
  if (!BLEND_ON || config.ntsc || (unsigned)row >= 576 || w > 320 ||
      start < 0 || start >= w) return;
  out = blend_rows[row];
  if ((unsigned)raw >= bitmap.viewport.h || (reg[1] & 0x44) != 0x44 ||
      (vdp_dbg & 0x1c0))
  {
    memset(out + start, 0, (w - start) * sizeof(*out));
    return;
  }
#ifdef BLEND_TRACE
  {
    uint16 *scroll = (uint16 *)&vram[hscb + ((raw & hscroll_mask) << 2)];
    blend_phase[row][0] = scroll[0] & 3;
    blend_phase[row][1] = scroll[1] & 3;
  }
#endif
  for (x = start; x < w; x++)
  {
    out[x].a = dbg_bga[32+x];
    out[x].b = dbg_bgb[32+x];
    out[x].s = dbg_obj[32+x];
    out[x].valid = (dbg_bgb[32+x] & 128) || ((reg[0] & 0x20) && x < 8) ? 0 : (1 | (reg[12] & 8));
  }
}
#define WANT_RAW (BLEND_ON && !config.ntsc)
#else
#define WANT_RAW 0
#define blend_capture(raw,row,start) ((void)0)
#endif
