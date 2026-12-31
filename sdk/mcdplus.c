// SPDX-License-Identifier: MIT
#include "mcdplus.h"
#define B(a) (*(volatile u8 *)(a))
#define W(a) (*(volatile u16 *)(a))
#define CMD (*(volatile u32 *)0xc00004)
#define DATA W(0xc00000)
#define MD W(0x3f7fe)
#define ORDER W(0xa12010)
#define STATUS W(0xa12020)
#define MODE B(0xa12003)
#define BASE 0xf80000UL
#define LIMIT 0xff0000UL
static u16 caps,mode,objects,classic;
static u32 next;
static VRAMRegion region;

static u16 readV(u32 addr){
    CMD=addr;
    return DATA;
}
static void writeV(u32 addr,u16 val){
    CMD=addr;
    DATA=val;
}
static void key(u16 reg){
    CMD=0x9fa50000UL|reg;
}
static bool mdID(void){
    W(0x3f7fa)=0xcd54;
    bool ok=W(0x3f7f6)==0x4241 && W(0x3f7f8)==0x5445;
    W(0x3f7fa)=0;
    return ok;
}
#define SVP_CFG W(0xa1500a)
#define SVP_RUN W(0xa15008)
#define SVP_XST W(0xa15000)
static bool testSVP(void);
static bool probeSVP(void){
    u32 signature;
    __asm__ volatile("move.l 0x1c8.w,%0":"=d"(signature));
    return signature==0x5356502bUL && testSVP();
}
static bool testSVP(void){
    u16 saved=SVP_CFG;
    if(saved&~0x1f13)return FALSE;
    SVP_CFG=0x1013;
    bool ok=SVP_CFG==0x1013;
    SVP_CFG=2;
    ok=ok && SVP_CFG==2;
    SVP_CFG=saved;
    return ok;
}
// Screen off, auto-increment zero: both transfers overwrite one saved word.
static u16 timedDMA(u16 fast){
    key(0x9b00|fast);
    u16 start=GET_VCOUNTER;
    DMA_doDmaFast(DMA_VRAM,(void *)0x200,0,2048,0);
    VDP_waitDMACompletion();
    return (GET_VCOUNTER-start)&255;
}
static bool probeDMA(void){
    u16 saved=readV(0);
    u8 inc=VDP_getAutoInc();
    u16 normal=timedDMA(0);
    u16 fast=timedDMA(1);
    key(0x9b00);
    writeV(0x40000000,saved);
    VDP_setAutoInc(inc);
    return normal<40 && fast && fast+3<normal;
}
// Only an 8-bit link can reach entry 128. Test with one opaque pixel
// on line 32, before game assets are loaded. Keep SGDK's SAT base.
static bool probeObjects(void){
    u8 reg=VDP_getReg(1), inc=VDP_getAutoInc(), sat=VDP_getReg(5);
    u16 saved[8],pixel=readV(0x00200000);
    u16 base=VDP_SPRITE_TABLE&0xf800;
    u32 addr=((u32)(base&0x3fff)<<16)|(base>>14);
    if(!base)return FALSE;
    VDP_setAutoInc(2);
    key(0x9a01);
    // The core uses the register as is; the emulator rounds it down to 2 KB.
    VDP_setReg(5,base>>9);
    writeV(0x40200000,0x1000);
    for(u16 i=0;i<2;i++){
        CMD=addr|((u32)i<<26);
        for(u16 j=0;j<4;j++)saved[i*4+j]=DATA;
        CMD=0x40000000UL|addr|((u32)i<<26);
        DATA=160; DATA=i?0:128; DATA=1; DATA=136;
    }
    VDP_setReg(1,reg|64);
    u16 t=12000;
    while(GET_VCOUNTER!=28 && --t){}
    (void)W(VDP_CTRL_PORT);
    while(t && GET_VCOUNTER<36)--t;
    bool found=t && GET_VDP_STATUS(VDP_SPRCOLLISION_FLAG);
    VDP_setReg(1,reg);
    // Rewrite the original first entry last, with the original SAT mask.
    u16 first=(VDP_SPRITE_TABLE>>10)&1;
    for(u16 j=0;j<2;j++){
        u16 i=j^first^1;
        if(j){key(0x9a00); VDP_setReg(5,sat);}
        CMD=0x40000000UL|addr|((u32)i<<26);
        for(u16 k=0;k<4;k++)DATA=saved[i*4+k];
    }
    writeV(0x40200000,pixel);
    VDP_setAutoInc(inc);
    return found;
}
u16 MCP_caps(void){return caps;}
u16 MCP_init(void){
    if(next)return caps;
    SYS_disableInts();
    VDP_waitDMACompletion();
    caps=mode=classic=0;
    u8 reg=VDP_getReg(1);
    VDP_setReg(1,reg&0x3f);
    u16 old=readV(0x100020);
    key(0x9e05);
    u16 hi=readV(0x1900020);
    writeV(0xc1900000,0x5ab5);
    writeV(0xc0100000,0x42c7);
    if((readV(0x1900020)&32767)==0x5ab5) caps|=MCP_COLOR;
    if(caps&MCP_COLOR){
        // 1.5 ignores bit 3 and stores the value as it is
        key(0x9e0d);
        writeV(0xc1900000,0x0e42);
        u16 seen=readV(0x1900020)&0xeee;
        key(0x9e05);
        if(seen==0xe42 && (readV(0x1900020)&32767)==0x7d24)caps|=MCP_CLASSIC;
    }
    writeV(0xc1900000,hi);
    key(0x9e00);
    writeV(0xc0100000,old);
    // Conservative policy: do not opt stock profiles into software overrides.
    if(caps&MCP_COLOR){
        if(probeDMA())caps|=MCP_FAST_DMA;
        if(probeObjects())caps|=MCP_SAT256|MCP_SPR_BANK|MCP_TILE_BANK|MCP_DITHER;
    }
    if(probeSVP())caps|=MCP_SVP;

    // Probe A16, restoring both words even if they alias.
    VDP_setReg(1,(reg&0xbf)|128);
    old=readV(0); hi=readV(4);
    writeV(0x40000000,0x55aa);
    writeV(0x40000004,0xa55a);
    if(readV(0)==0x55aa && readV(4)==0xa55a) caps|=MCP_VRAM;
    writeV(0x40000004,hi);
    writeV(0x40000000,old);
    VDP_setReg(1,reg);

    bool held=Z80_getAndRequestBus(TRUE);
    key(0x9c01);
    old=W(LIMIT); hi=W(BASE);
    W(LIMIT)=0x1234; W(BASE)=0xa5cc;
    bool ram=W(LIMIT)==0x1234 && W(BASE)==0xa5cc;
    W(BASE)=hi; W(LIMIT)=old;
    if(ram)caps|=MCP_RAM;
    MCP_resetHeap();
    key(0x9d01);
    old=B(0xa00000); hi=B(0xa02000);
    B(0xa00000)=90; B(0xa02000)=165;
    bool banked=B(0xa00000)==90 && B(0xa02000)==165;
    B(0xa02000)=hi; B(0xa00000)=old;
    if(banked){
        // Only touch the page register after ruling out the stock mirror.
        u8 saved[8];
        for(u16 i=0;i<8;i++){B(0xa06100)=i; saved[i]=B(0xa02000);}
        for(u16 i=0;i<8;i++){B(0xa06100)=i; B(0xa02000)=i+1;}
        for(u16 i=0;i<8;i++){
            B(0xa06100)=i;
            if(B(0xa02000)!=i+1)banked=FALSE;
            B(0xa02000)=saved[i];
        }
        B(0xa06100)=1;
        if(banked)caps|=MCP_ZRAM;
    }
    if(!held) Z80_releaseBus();

    old=ORDER; hi=W(0xa12012);
    ORDER=0xa9d2; W(0xa12012)=0x562d;
    if(ORDER==0xa9d2 && W(0xa12012)==0x562d) caps|=MCP_CD;
    ORDER=old; W(0xa12012)=hi;
    if(mdID()) caps|=MCP_MD;
    SYS_enableInts();
    return caps;
}

static void colorKey(bool full){key(0x9e00|(mode==256?5:mode==128?3:mode?1:0)|(classic && !full?8:0));}
bool MCP_setMode(u16 colors){
    if(colors && (!(caps&MCP_COLOR) || (colors!=64 && colors!=128 && colors!=256))) return FALSE;
    if(colors!=256 && (objects&6))return FALSE;
    SYS_disableInts();
    mode=colors;
    if(!colors)classic=0;
    if(caps&MCP_COLOR) colorKey(FALSE);
    SYS_enableInts();
    return TRUE;
}
bool MCP_setClassic(bool on){
    if(on && (!(caps&MCP_CLASSIC) || !mode))return FALSE;
    SYS_disableInts();
    classic=on;
    if(caps&MCP_COLOR) colorKey(FALSE);
    SYS_enableInts();
    return TRUE;
}
static u16 expand(u16 x){return (x<<2)|(x>>1);}
u16 MCP_fromMD(u16 c){
    return MCP_RGB(expand((c>>1)&7),expand((c>>5)&7),expand((c>>9)&7));
}
static u16 native(u16 c){
    return ((c>>1)&14)|((c>>2)&0xe0)|((c>>3)&0xe00);
}
static bool range(u16 i,u16 n){return n && (u32)i+n<=(mode?mode:64);}
bool MCP_setColors(u16 i,const u16 *p,u16 n){
    if(!p || !range(i,n))return FALSE;
    SYS_disableInts();
    u8 inc=VDP_getAutoInc();
    VDP_setAutoInc(2);
    if(classic)colorKey(TRUE);
    CMD=0xc0000000UL|((u32)i<<17);
    while(n--){u16 c=*p++; DATA=mode?(c&32767):native(c);}
    if(classic)colorKey(FALSE);
    VDP_setAutoInc(inc);
    SYS_enableInts();
    return TRUE;
}
bool MCP_setColor(u16 i,u16 c){return MCP_setColors(i,&c,1);}
bool MCP_setPalette(u16 pal,const u16 *p){return pal<16 && MCP_setColors(pal*16,p,16);}
u16 MCP_getColor(u16 i){
    if(!range(i,1))return 0;
    SYS_disableInts();
    if(classic)colorKey(TRUE);
    u16 c=readV(0x20|((u32)i<<17));
    if(classic)colorKey(FALSE);
    SYS_enableInts();
    return mode?(c&32767):MCP_fromMD(c);
}
bool MCP_getColors(u16 i,u16 *p,u16 n){
    if(!p || !range(i,n))return FALSE;
    SYS_disableInts();
    u8 inc=VDP_getAutoInc();
    VDP_setAutoInc(2);
    if(classic)colorKey(TRUE);
    CMD=0x20|((u32)i<<17);
    while(n--){u16 c=DATA; *p++=mode?(c&32767):MCP_fromMD(c);}
    if(classic)colorKey(FALSE);
    VDP_setAutoInc(inc);
    SYS_enableInts();
    return TRUE;
}
static u16 blend(u16 a,u16 b,u16 weight){
    return (a*(256-weight)+b*weight+128)>>8;
}
bool MCP_fade(u16 i,const u16 *p,u16 n,u16 frames){
    if(!range(i,n))return FALSE;
    if(!frames){
        if(p)return MCP_setColors(i,p,n);
        for(u16 k=0;k<n;k++)MCP_setColor(i+k,0);
        return TRUE;
    }
    u16 *src=MEM_alloc(n*4);
    if(!src)return FALSE;
    MCP_getColors(i,src,n);
    for(u32 t=1;t<=frames;t++){
        u16 weight=(t<<8)/frames;
        for(u16 k=0;k<n;k++){
            u16 a=src[k],b=p?p[k]:0,v=0;
            for(u16 s=0;s<15;s+=5)v|=(u16)blend((a>>s)&31,(b>>s)&31,weight)<<s;
            src[n+k]=v;
        }
        SYS_doVBlankProcess();
        MCP_setColors(i,src+n,n);
    }
    MEM_free(src);
    return TRUE;
}
void MCP_resetHeap(void){next=(caps&MCP_RAM)?BASE:LIMIT;}
u32 MCP_freeBytes(void){return next?LIMIT-next:0;}
void *MCP_alloc(u32 n){
    if(!n || n>MCP_freeBytes())return NULL;
    void *p=(void *)next;
    next+=(n+3)&~3UL;
    return p;
}

// The emulator (like a console with 2 VRAM chips) rearranges the bytes when
// the width changes; the MiSTer core keeps every address where it was.
static bool linearVRAM(void){
    static u8 known;
    if(!known){
        u8 reg=VDP_getReg(1), inc=VDP_getAutoInc();
        VDP_waitDMACompletion();
        VDP_setAutoInc(2);
        CMD=0x00020000UL; u16 old=DATA;
        CMD=0x40020000UL; DATA=0x1234;
        VDP_setReg(1,(reg&0xbf)|128);
        CMD=0x00020000UL; u16 seen=DATA;
        VDP_setReg(1,reg&127);
        CMD=0x40020000UL; DATA=old;
        VDP_setReg(1,reg);
        VDP_setAutoInc(inc);
        known=(seen==0x1234)?2:1;
    }
    return known==2;
}
// Switching width reinterprets chip 0. Each 1 KiB of the original layout
// occupies the odd bytes of 2 KiB in wide mode. A1 selects the second
// half and A0 is inverted. Compact forwards, expand backwards so the
// destination never destroys unread data. Borrow the region metadata
// buffer only before initialisation or after its last use.
static void changeWidth(bool wide){
    SYS_disableInts();
    VDP_waitDMACompletion();
    bool linear=linearVRAM();
    u8 reg=VDP_getReg(1), inc=VDP_getAutoInc();
    VDP_setReg(1,(reg&0xbf)|128);
    VDP_setAutoInc(2);
    u16 *buf=region.vram;
    for(u16 m=0;!linear && m<64;m++){
        u16 page=wide?m:63-m;
        u32 lo=((u32)(page&15)<<26)|(page>>4);
        u32 hi=((u32)(page&7)<<27)|(page>>3);
        if(wide){
            CMD=hi;
            for(u16 half=0;half<2;half++)
                for(u16 j=half;j<512;j+=2){
                    u16 l=DATA&255;
                    buf[j]=(DATA<<8)|l;
                }
            CMD=0x40000000UL|lo;
            for(u16 j=0;j<512;j++)DATA=buf[j];
        }else{
            CMD=lo;
            for(u16 j=0;j<512;j++)buf[j]=DATA;
            CMD=0x40000000UL|hi;
            for(u16 half=0;half<2;half++)
                for(u16 j=half;j<512;j+=2){
                    DATA=buf[j]&255;
                    DATA=buf[j]>>8;
                }
        }
    }
    VDP_setAutoInc(inc);
    VDP_setReg(1,wide?reg|128:reg&127);
    SYS_enableInts();
}
VRAMRegion *MCP_tiles(void){
    if(!(caps&MCP_VRAM))return NULL;
    if(!region.vram){
        // VRAM_createRegion dereferences its allocation even on OOM.
        region.vram=MEM_alloc(2049*2);
        if(!region.vram)return NULL;
        region.startIndex=2048; region.endIndex=4095;
        changeWidth(TRUE);
        VRAM_clearRegion(&region);
    }
    return &region;
}
bool MCP_loadTiles(u16 i,const u32 *tiles,u16 n){
    if(!region.vram || !tiles || !n || i<2048 || (u32)i+n>4096)return FALSE;
    SYS_disableInts();
    u8 inc=VDP_getAutoInc();
    VDP_setAutoInc(2);
    CMD=0x40000000UL|((u32)(i&511)<<21)|(i>>9);
    for(u16 j=0;j<n*8;j++){
        u32 row=*tiles++;
        DATA=row>>16; DATA=row;
    }
    VDP_setAutoInc(inc);
    SYS_enableInts();
    return TRUE;
}
bool MCP_banks(bool a,bool b,bool sp){
    if(!region.vram)return FALSE;
    VDP_setReg(14,(a?1:0)|(b?16:0));
    VDP_setReg(6,sp?32:0);
    return TRUE;
}
void MCP_releaseTiles(void){
    if(!region.vram)return;
    MCP_banks(FALSE,FALSE,FALSE);
    changeWidth(FALSE);
    VRAM_releaseRegion(&region);
}

bool MCP_copyVRAM(u16 dest,const void *src,u16 words){
    if(!src || !words || (((u32)src|dest)&1) || (u32)dest+2UL*words>65536)return FALSE;
    SYS_disableInts();
    VDP_waitDMACompletion();
    u8 inc=VDP_getAutoInc();
    if(caps&MCP_FAST_DMA)key(0x9b01);
    DMA_doDma(DMA_VRAM,(void *)src,dest,words,2);
    VDP_waitDMACompletion();
    if(caps&MCP_FAST_DMA)key(0x9b00);
    VDP_setAutoInc(inc);
    SYS_enableInts();
    return TRUE;
}
bool MCP_objects(bool big,bool sp,bool bg){
    if(!(caps&MCP_SAT256) || ((sp || bg) && mode!=256))return FALSE;
    objects=(big?1:0)|(sp?2:0)|(bg?4:0);
    key(0x9a00|objects);
    return TRUE;
}
bool MCP_spriteLink(u16 *field,u16 link,u16 bank){
    if(!field || link>((objects&1)?255:127) || bank>((objects&2)?3:0))return FALSE;
    *field=(*field&0x0f00)|(bank<<12)|link;
    return TRUE;
}
bool MCP_tileBank(VDPPlane plane,u16 group,u16 bank){
    if(!(objects&4) || (plane!=BG_A && plane!=BG_B) || group>31 || bank>3)return FALSE;
    key(0x9900|(plane==BG_B?128:0)|(group<<2)|bank);
    return TRUE;
}
bool MCP_planeBank(VDPPlane plane,u16 bank){
    for(u16 g=0;g<32;g++)if(!MCP_tileBank(plane,g,bank))return FALSE;
    return TRUE;
}
bool MCP_merge(u16 layers){
    if(!(caps&MCP_DITHER) || layers>15)return FALSE;
    key(0x9800|layers);
    return TRUE;
}
// MCD+ 1.5: wakes the SVP in a cartridge without the "SVP+" header, until reset.
bool MCP_svpUnlock(void){
    if(caps&MCP_SVP)return TRUE;
    *(vu32 *)0xa1500c=0x5356502bUL;
    if(W(0xa1500e)!=0x0142 || !testSVP())return FALSE;
    caps|=MCP_SVP;
    return TRUE;
}
bool MCP_svpHide(bool hide){
    if(!(caps&MCP_SVP))return FALSE;
    SVP_CFG=hide?0x2000:0;
    return TRUE;
}
bool MCP_svpLoad(u16 bank,const u16 *program,u16 words){
    if(!(caps&MCP_SVP) || bank>31 || words>0xfc00)return FALSE;
    u16 saved=SVP_CFG;
    if(!MCP_svpMemory(0,FALSE,bank>>2,FALSE))return FALSE;
    vu16 *to=(vu16 *)(0x300800+((u32)(bank&3)<<17));
    bool ok=TRUE;
    for(u16 i=0;i<words;i++){
        to[i]=program[i];
        if(to[i]!=program[i])ok=FALSE;
    }
    SVP_CFG=saved;
    return ok;
}
bool MCP_svpStartRAM(u16 bank,u16 speed){
    if(!(caps&MCP_SVP) || bank>31 || speed>2)return FALSE;
    SVP_RUN=0x8400|(speed<<8)|bank;
    return TRUE;
}
bool MCP_svpMemory(u16 bank,bool upper,s16 page,bool late){
    if(!(caps&MCP_SVP) || bank>3 || page< -1 || page>7)return FALSE;
    u16 cfg=bank|(upper?16:0)|(page<0?0:0x800|(page<<8))|(late?0x1000:0);
    SVP_CFG=cfg;
    return SVP_CFG==cfg;
}
bool MCP_svpStart(u16 bank,u16 speed){
    if(!(caps&MCP_SVP) || bank>31 || speed>2)return FALSE;
    SVP_RUN=0x8000|(speed<<8)|bank;
    return TRUE;
}
bool MCP_svpStop(void){
    if(!(caps&MCP_SVP))return FALSE;
    SVP_RUN=0;
    return TRUE;
}
bool MCP_svpSend(u16 value){
    if(!(caps&MCP_SVP))return FALSE;
    SVP_XST=value;
    return TRUE;
}
u16 MCP_svpRead(void){return (caps&MCP_SVP)?SVP_XST:0;}

static bool command(u16 cmd){
    if(!(caps&MCP_MD))return FALSE;
    SYS_disableInts();
    W(0x3f7fa)=0xcd54;
    MD=cmd;
    u16 timeout=30000;
    while(MD && --timeout){}
    bool ok=timeout && (cmd!=0x1600 || (W(0x3f7fc)&1));
    W(0x3f7fa)=0;
    SYS_enableInts();
    return ok;
}
bool MCP_play(u8 track,bool loop){return track && command((loop?0x1200:0x1100)|track);}
bool MCP_pause(void){return command(0x1300);}
bool MCP_playing(void){return command(0x1600);}

// Sub CPU monitor, linked into ROM as position-independent 68000 code.
// First word of Word RAM is complemented on command 1. Command 2 loads
// a looping RF5C164 sample from Word RAM. Status is published before RET.
extern const u16 mcpStart[],mcpEnd[];
__asm__(
".section .rodata.mcp,\"a\"\n.even\n.global mcpStart,mcpEnd\nmcpStart:\n"
"move.w #0x2700,%sr\n"
"lea 0xff8000,%a5\n"
"lea 0xff0001,%a4\n"
"moveq #0,%d7\n"
"move.w #0xa55a,0x70(%a5)\n"
"move.w #0xc355,0x7000\n"
"move.w #0x39b6,0x107000\n"
"cmpi.w #0xc355,0x7000\nbne 1f\n"
"cmpi.w #0x39b6,0x107000\nbne 1f\n"
"ori.w #64,%d7\n"
"1: move.b #255,16(%a4)\nbsr mcpDelay\n"
"move.b #128,14(%a4)\nbsr mcpDelay\n"
"move.b #85,0x2000(%a4)\nbsr mcpDelay\n"
"cmpi.b #85,0x2000(%a4)\nbne 2f\n"
"ori.w #128,%d7\n"
"2: move.w %d7,0x22(%a5)\n"
"move.w #0x4d43,0x20(%a5)\n"
"mcpWait: btst #1,3(%a5)\nbeq mcpWait\n"
"lea 0x80000,%a0\n"
"move.w 0x10(%a5),%d0\n"
"cmpi.w #1,%d0\nbne 3f\nnot.w (%a0)\nbra mcpReturn\n"
"3: move.b #255,16(%a4)\nbsr mcpDelay\n"
"cmpi.w #2,%d0\nbne mcpReturn\n"
"move.b #128,14(%a4)\nbsr mcpDelay\n"
"lea 0x2000(%a4),%a1\n"
"move.w 0x12(%a5),%d1\nsubq.w #1,%d1\n"
"4: move.b (%a0)+,(%a1)\naddq.l #2,%a1\nbsr mcpDelay\ndbra %d1,4b\n"
"move.b #255,(%a1)\nbsr mcpDelay\n"
"move.b #0xc0,14(%a4)\nbsr mcpDelay\n"
"move.b 0x16(%a5),(%a4)\nbsr mcpDelay\n"
"move.b 0x17(%a5),2(%a4)\nbsr mcpDelay\n"
"move.b 0x15(%a5),4(%a4)\nbsr mcpDelay\n"
"move.b 0x14(%a5),6(%a4)\nbsr mcpDelay\n"
"clr.b 8(%a4)\nbsr mcpDelay\nclr.b 10(%a4)\nbsr mcpDelay\n"
"clr.b 12(%a4)\nbsr mcpDelay\nmove.b #254,16(%a4)\n"
"mcpReturn: move.w 0x18(%a5),0x24(%a5)\n"
"ori.b #1,3(%a5)\nbra mcpWait\n"
"mcpDelay: moveq #18,%d2\n5: dbra %d2,5b\nrts\n"
"mcpEnd:\n.previous\n");

static bool running,monitor;
bool MCP_boot(const u16 *image,u32 words){
    if(!(caps&MCP_CD) || !image || !words || words>0xff00)return FALSE;
    running=monitor=FALSE;
    caps&=~(MCP_SUBRAM|MCP_RICOH|MCP_WORD);
    W(0xa12002)=0xff00;
    B(0xa12001)=3; B(0xa12001)=2; B(0xa12001)=0;
    for(u16 i=0;i<16383;i++)__asm__ volatile("nop");
    u16 t=30000;
    do {B(0xa12001)=2;} while(!(B(0xa12001)&2) && --t);
    if(!t)return FALSE;
    W(0xa12002)=0;
    volatile u16 *p=(volatile u16 *)0x420000;
    p[0]=7; p[1]=0xfffc;
    for(u16 i=2;i<256;i+=2){p[i]=0; p[i+1]=0x200;}
    for(u32 i=0;i<words;i++)p[256+i]=image[i];
    for(u32 i=0;i<words;i++)if(p[256+i]!=image[i])return FALSE;
    for(u16 i=0;i<8;i++)W(0xa12010UL+2*i)=0;
    B(0xa12001)=1;
    running=TRUE;
    return TRUE;
}
static bool owned(void){return running && (MODE&5)==1;}
static bool valid(u32 off,u32 n){
    return !(off&1) && off<0x40000 && n && n<=(0x40000-off)/2 && owned();
}
bool MCP_wordWrite(u32 off,const u16 *p,u32 n){
    if(!p || !valid(off,n))return FALSE;
    volatile u16 *d=(volatile u16 *)(0x600000+off);
    while(n--)*d++=*p++;
    return TRUE;
}
bool MCP_wordRead(u32 off,u16 *p,u32 n){
    if(!p || !valid(off,n))return FALSE;
    volatile u16 *s=(volatile u16 *)(0x600000+off);
    while(n--)*p++=*s++;
    return TRUE;
}
bool MCP_exchange(void){
    if(!owned())return FALSE;
    if(monitor)W(0xa12018)++;
    MODE=2;
    for(u32 i=0;i<200000;i++)
        if(owned() && (!monitor || W(0xa12024)==W(0xa12018)))return TRUE;
    return FALSE;
}
bool MCP_worker(void){
    if(!MCP_boot(mcpStart,((u32)mcpEnd-(u32)mcpStart)/2))return FALSE;
    for(u32 i=0;i<100000;i++)if(STATUS==0x4d43)break;
    if(STATUS!=0x4d43)return FALSE;
    monitor=TRUE;
    caps|=W(0xa12022)&(MCP_SUBRAM|MCP_RICOH);
    ORDER=1;
    if(!owned()){
        MODE=2;
        for(u32 i=0;i<100000 && !owned();i++)__asm__ volatile("nop");
    }
    u16 a=0x4567,b=0;
    if(!MCP_wordWrite(0,&a,1) || !MCP_exchange() || !MCP_wordRead(0,&b,1) || b!=0xba98)return FALSE;
    caps|=MCP_WORD;
    return TRUE;
}
bool MCP_pcm(const u8 *wave,u16 n,u16 step,u8 vol,u8 pan){
    if(!monitor || !(caps&MCP_RICOH) || !wave || !n || n>4095 || !owned())return FALSE;
    for(u16 i=0;i<n;i++)B(0x600000UL+i)=wave[i];
    W(0xa12012)=n; W(0xa12014)=step; W(0xa12016)=((u16)vol<<8)|pan;
    ORDER=2;
    bool ok=MCP_exchange();
    ORDER=1;
    return ok;
}
bool MCP_silence(void){
    if(!monitor || !(caps&MCP_RICOH) || !owned())return FALSE;
    ORDER=3;
    bool ok=MCP_exchange();
    ORDER=1;
    return ok;
}
