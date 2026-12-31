/* RGB565 post-pass. All comparisons and taps read unmodified samples.
 * A run is a chain of edges with the same upper layer, not a chain of
 * identical colours. Lower colours can be completely unrelated. */
#ifndef GX_BLEND_FILTER_H
#define GX_BLEND_FILTER_H
#include <stdint.h>
#include <string.h>
#include "blend.h"

enum { GRID = 8, SOLID = 10, PAIRS = 20, WEAVE = 12 };
enum { NONE, GRID_MARK, PAIR_MARK, SOLID_MARK, ALL_MARK };
typedef struct { uint8_t owner, holes; } blend_site;
typedef struct { uint8_t grid[320], solid[320], pairs[320], weave[320], tram[320]; } blend_history;

/* Priority order low to high: backdrop, B, A/W, OBJ, B+, A/W+, OBJ+.
 * holes bit 0/1/2 = B/A/OBJ has index zero. Bit 3 distinguishes Window.
 * Lighting operators are not transparent sprite samples. */
static inline blend_site blend_info(blend_raw p)
{
  unsigned b = (p.b & 15) != 0, a = (p.a & 15) != 0, s = (p.s & 15) != 0;
  unsigned top = s && (p.s & 64) ? 6 : a && (p.a & 64) ? 5 :
                 b && (p.b & 64) ? 4 : s ? 3 : a ? 2 : b;
  blend_site z;
  z.owner = top;
  z.holes = ((!b) | (!a << 1) | (!s << 2) | ((p.a >> 4) & 8));
  if (!p.valid || ((p.valid & 8) && (p.s & 62) == 62 && (top == 3 || top == 6)))
    z.owner = 7; /* boundary */
  return z;
}

static inline unsigned blend_edge(blend_site a, blend_site b)
{
  static const uint8_t bit[8] = {0,1,2,4,1,2,4,0};
  blend_site high = a.owner > b.owner ? a : b;
  blend_site low  = a.owner > b.owner ? b : a;
  if (a.owner == b.owner || ((a.holes ^ b.holes) & 8) ||
      !(low.holes & bit[high.owner])) return 0;
  return high.owner | (high.holes & 8);
}

static inline uint16_t blend_rgb(uint32_t l, uint32_t c, uint32_t r)
{
  /* Separate green so that neither sum can carry into another channel. */
  unsigned rb = (l & 0xf81f) + 2*(c & 0xf81f) + (r & 0xf81f) + 0x1002;
  unsigned g  = (l & 0x07e0) + 2*(c & 0x07e0) + (r & 0x07e0) + 0x0040;
  return ((rb >> 2) & 0xf81f) | ((g >> 2) & 0x07e0);
}

/* Interleaved low-priority planes: A on one parity, B on the other.
 * Follow the underlying pattern even when sprites obscure the picture.
 * A double gap, window, high priority or overlapping planes ends the run. */
static inline int weave_edge(blend_site a, blend_site b, blend_raw l, blend_raw r, int x)
{
  unsigned f, g;
  if (a.owner==7 || b.owner==7 || ((l.a|r.a)&128) ||
      ((l.a&64) && (l.a&15)) || ((r.a&64) && (r.a&15)) ||
      ((l.b&64) && (l.b&15)) || ((r.b&64) && (r.b&15))) return 0;
  f = !(a.holes&2) || !(b.holes&1);
  g = !(b.holes&2) || !(a.holes&1);
  return f==g ? 0 : 1 + (f ^ (x&1));
}

/* Normal retains half the contrast of 2x2 checks. Round only once. */
static inline uint16_t blend_half(uint32_t l, uint32_t c, uint32_t r)
{
  unsigned rb = (l & 0xf81f) + 6*(c & 0xf81f) + (r & 0xf81f) + 0x2004;
  unsigned g  = (l & 0x07e0) + 6*(c & 0x07e0) + (r & 0x07e0) + 0x0080;
  return ((rb >> 3) & 0xf81f) | ((g >> 3) & 0x07e0);
}

/* Grow overlapping accepted windows. A zero between two windows is a
 * hard boundary even when the keys on either side happen to be equal. */
static inline void blend_accept(uint8_t *m, int x, int length, int key, int *last)
{
  int start = *last == x-1 ? x : x+1-length;
  memset(m+start, key, x+1-start);
  *last = x;
}

static void blend_line(const uint16_t *src, uint16_t *dst, const blend_raw *raw,
                       int w, blend_history *prev, int mode, int strong,
                       int debug, uint8_t *trace)
{
  blend_site site[320];
  uint8_t grid[320]={0}, pairs[320]={0}, solid[320]={0}, weave[320]={0}, tram[320]={0};
  int soft = (ext_tramas & 7) && mode != 3;
  int x, g=0, p=0, o=0, ge=-2, pe=-2, oe=-2;
  unsigned kg=0, kp=0, ko=0, kw=0;
  int t=0, te=-2, tr=-2, back[2]={-100,-100};
  static const uint16_t ink[] = {0, 0x07ff, 0xffe0, 0xf81f, 0x07e0};

  for (x=0; x<w; ++x) site[x] = blend_info(raw[x]);
  if (soft)
  {
    /* Same rule as below for opaque dithers, but the program vouches for its
     * picture: four links are enough, or two if the line above has the same
     * check with the phase inverted (never a thin vertical line). */
    for (x=0; x<w; ++x)
    {
      static const uint8_t bit[8] = {0,1,2,4,1,2,4,0};
      unsigned key = 0;
      if (x && (bit[site[x].owner] & ext_tramas) &&
          site[x].owner == site[x-1].owner &&
          !((site[x].holes ^ site[x-1].holes) & 8) && src[x] != src[x-1])
        key = site[x].owner | (site[x].holes & 8);
      o = !key ? 0 : (key == ko && x >= 2 && src[x] == src[x-2]) ? o+1 : 1;
      ko = key;
      {
        unsigned hit = o >= 2 ? key | (src[x] > src[x-1] ? 16 : 0) : 0;
        if (o >= 4) { memset(tram+x-3,key,4); tr=x; }
        else if (hit && prev->tram[x] == (hit ^ 16)) { memset(tram+x-1,key,2); tr=x; }
        prev->tram[x] = hit;
      }
    }
    o=0; ko=0;
  }
  if (mode == 1 || mode == 2)
  {
    for (x=0; x<w; ++x)
    {
      unsigned key = x ? blend_edge(site[x],site[x-1]) : 0;
      g = !key ? 0 : key == kg ? g+1 : 1;
      kg = key;
      if (g >= GRID-1 && prev->grid[x] == key)
        blend_accept(grid,x,GRID-1,key,&ge);
      prev->grid[x] = g >= GRID-1 ? key : 0;

      key = x ? weave_edge(site[x-1],site[x],raw[x-1],raw[x],x) : 0;
      t = !key ? 0 : key==kw ? t+1 : 1;
      kw = key;
      if (t >= WEAVE-1 && prev->weave[x]==key)
        blend_accept(weave,x,WEAVE-1,key,&te);
      prev->weave[x] = t >= WEAVE-1 ? key : 0;

      /* Five periods in three consecutive rows. The key is independent
       * of phase. A missing row or a change of plane resets the depth. */
      key = w == 320 && x >= 2 ? blend_edge(site[x],site[x-2]) : 0;
      p = !key ? 0 : key == kp ? p+1 : 1;
      kp = key;
      if (p >= PAIRS-2)
      {
        unsigned hit = key;
        if ((prev->pairs[x]&15)==key) hit |= 16;
        if (prev->pairs[x]==(key|16)) blend_accept(pairs,x,PAIRS-2,key,&pe);
        prev->pairs[x]=hit;
      }
      else prev->pairs[x]=0;
      if (mode == 2 && !soft)
      {
        key = 0;
        if (x && site[x].owner && site[x].owner < 7 &&
            site[x].owner == site[x-1].owner &&
            !((site[x].holes ^ site[x-1].holes) & 8) && src[x] != src[x-1])
          key = site[x].owner | (site[x].holes & 8);
        o = !key ? 0 : (key == ko && x >= 2 && src[x] == src[x-2]) ? o+1 : 1;
        ko = key;
        /* Require six rows for opaque textures, rejecting short signs. */
        if (o >= SOLID-1)
        {
          unsigned depth = (prev->solid[x]&15)==key ? prev->solid[x]>>4 : 0;
          if (depth>=5) blend_accept(solid,x,SOLID-1,key,&oe);
          else ++depth;
          prev->solid[x] = (depth<<4) | key;
        }
        else prev->solid[x] = 0;
      }
    }
  }

  if (mode != 3 && tr < 0 && te < 0 && ge < 0 && pe < 0 && oe < 0)
  {
    memcpy(dst,src,w*sizeof(*src));
    if (trace) memset(trace,0,w);
    return;
  }

  /* Mark links, not entire pixels: adjacent runs never borrow a sample
   * across their seam. A wall may contribute one spurious opaque endpoint.
   * Disconnect it if its colour repeats into the wall. */
  for (x=1; x<w; ++x)
    if (grid[x] &&
        ((x>=2 && site[x-1].owner == (grid[x]&7) &&
          site[x-2].owner == site[x-1].owner && src[x-2] == src[x-1]) ||
         (x+1<w && site[x].owner == (grid[x]&7) &&
          site[x+1].owner == site[x].owner && src[x+1] == src[x])))
      grid[x]=0;

  for (x=0; x<w; ++x)
  {
    int kind = GRID_MARK, d = 1;
    int left = grid[x], right = x+1<w && grid[x+1];
    int fallback=-1;
    if (te>=0)
    {
      if (!weave[x]) back[0]=back[1]=-100;
      if (site[x].owner<=2)
      {
        left |= weave[x] && site[x-1].owner<=2;
        right |= x+1<w && weave[x+1] && site[x+1].owner<=2;
        /* A single background dot between two strokes has no immediate
         * visible tap. Use only the opposite phase of this same run. */
        if (!left && !right && weave[x] && x+1<w && weave[x+1] &&
            x-back[1-(x&1)]<=23) fallback=back[1-(x&1)];
        back[x&1]=x;
      }
    }
    if (mode == 3)
    {
      kind = ALL_MARK;
      left = x && site[x-1].owner != 7 && site[x].owner != 7;
      right = x+1<w && site[x+1].owner != 7 && site[x].owner != 7;
    }
    else if (!left && !right && fallback<0)
    {
      kind = PAIR_MARK;
      d = 2;
      left = pairs[x];
      right = x+2<w && pairs[x+2];
      if (!left && !right)
      {
        kind = SOLID_MARK;
        d = 1;
        left = solid[x] | tram[x];
        right = x+1<w && (solid[x+1] | tram[x+1]);
      }
    }
    if (!left && !right && fallback<0) kind=NONE;
    if (trace) trace[x]=kind;
    if (kind)
    {
      uint16_t l = src[fallback>=0 ? fallback : left ? x-d : x+d];
      uint16_t r = src[fallback>=0 ? fallback : right ? x+d : x-d];
      dst[x] = debug ? ink[kind] : kind==PAIR_MARK && !strong ?
               blend_half(l,src[x],r) : blend_rgb(l,src[x],r);
    }
    else dst[x]=src[x];
  }
}
#endif
