#ifndef MOON_HUD_FONT_H
#define MOON_HUD_FONT_H
#include <stdint.h>

enum { HUD_FONT_14 = 0, HUD_FONT_11 = 1, HUD_FONT_9 = 2, HUD_FONT_SIZES = 3 };

/* Bake lazily on first use. y is the top of the line; x is integer. */
void hud_font_draw(int size, int x, int y, const char *text, int tracking,
                   const uint8_t rgba[4]);
int hud_font_width(int size, const char *text, int tracking);
int hud_font_height(int size);
/* Bytes of the RGBA atlas uploaded for this size, 0 before the first draw. */
int hud_font_atlas_bytes(int size);
#endif
