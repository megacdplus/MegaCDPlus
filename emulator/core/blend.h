#ifndef GX_BLEND_H
#define GX_BLEND_H
typedef struct { unsigned char a, b, s, valid; } blend_raw;
extern blend_raw blend_rows[576][320];
extern int blend_mode, blend_strong, blend_debug;
extern int ext_tramas; /* VDP register $18: the program asks for its dithers to be merged */
#define BLEND_ON (blend_mode || ext_tramas)
#endif
