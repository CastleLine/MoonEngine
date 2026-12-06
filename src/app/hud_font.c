/* Anti-aliased HUD type: Barlow Condensed baked by stb_truetype into one RGBA
   atlas per size, drawn with the engine's textured-quad path. */
#include "hud_font.h"
#include "launcher_fonts_data.h"
#include "platform/platform.h"
#include "../../third_party/stb/stb_truetype.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define HF_FIRST 32
#define HF_LAST 126
#define HF_GLYPHS (HF_LAST - HF_FIRST + 1)
#define HF_COLUMNS 12

typedef struct {
    int x, y, w, h, xoff, yoff, adv;
} hf_glyph;

typedef struct {
    int px, bake, ascent, descent, height;
    float inv;
    int aw, ah;
    hf_glyph glyph[HF_GLYPHS];
    plat_texture *tex;
    int bytes;
    int made;
} hf_font;

static hf_font fonts[HUD_FONT_SIZES] = {{.px = 14, .bake = 21},
                                        {.px = 11, .bake = 16},
                                        {.px = 9, .bake = 14}};

static int hf_index(int size)
{
    if (size == HUD_FONT_11)
        return HUD_FONT_11;
    if (size == HUD_FONT_9)
        return HUD_FONT_9;
    return HUD_FONT_14;
}

static int hf_build(hf_font *f)
{
    const unsigned char *ttf = launcher_ttf_BARLOWCONDENSED_SEMIBOLD;
    int ttf_bytes = (int)sizeof launcher_ttf_BARLOWCONDENSED_SEMIBOLD;
    stbtt_fontinfo info;
    int offset, cell_w = 0, cell_h = 0, rows;
    unsigned char *rgba;
    if (f->made)
        return 1;
    offset = stbtt_GetFontOffsetForIndex(ttf, 0);
    if (offset < 0 || !stbtt_InitFont(&info, ttf, offset)) {
        fprintf(stderr, "hud font: cannot open face at %d px\n", f->px);
        return 0;
    }
    {
        float scale = stbtt_ScaleForPixelHeight(&info, (float)f->bake);
        f->inv = (float)f->px / (float)f->bake;
        int a = 0, d = 0, gap = 0;
        stbtt_GetFontVMetrics(&info, &a, &d, &gap);
        f->ascent = (int)(a * scale);
        f->descent = (int)(-d * scale);
        f->height = (int)((f->ascent + f->descent) * f->inv + .5f);
        for (int i = 0; i < HF_GLYPHS; i++) {
            int w = 0, h = 0, xo = 0, yo = 0;
            unsigned char *bm = stbtt_GetCodepointBitmap(&info, scale, scale, HF_FIRST + i, &w,
                                                         &h, &xo, &yo);
            if (bm)
                stbtt_FreeBitmap(bm, NULL);
            f->glyph[i].w = w;
            f->glyph[i].h = h;
            f->glyph[i].xoff = xo;
            f->glyph[i].yoff = yo;
            {
                int adv = 0, lsb = 0;
                stbtt_GetCodepointHMetrics(&info, HF_FIRST + i, &adv, &lsb);
                f->glyph[i].adv = (int)(adv * scale);
            }
            if (w > cell_w)
                cell_w = w;
            if (h > cell_h)
                cell_h = h;
        }
        cell_w += 2;
        cell_h += 2;
        rows = (HF_GLYPHS + HF_COLUMNS - 1) / HF_COLUMNS;
        f->aw = cell_w * HF_COLUMNS;
        f->ah = cell_h * rows;
        rgba = calloc((size_t)f->aw * f->ah * 4, 1);
        if (!rgba)
            return 0;
        for (int i = 0; i < HF_GLYPHS; i++) {
            int w = 0, h = 0, xo = 0, yo = 0;
            unsigned char *bm = stbtt_GetCodepointBitmap(&info, scale, scale, HF_FIRST + i, &w,
                                                         &h, &xo, &yo);
            f->glyph[i].x = (i % HF_COLUMNS) * cell_w + 1;
            f->glyph[i].y = (i / HF_COLUMNS) * cell_h + 1;
            if (!bm)
                continue;
            for (int gy = 0; gy < h; gy++)
                for (int gx = 0; gx < w; gx++) {
                    unsigned char cov = bm[gy * w + gx];
                    size_t at;
                    if (!cov)
                        continue;
                    at = ((size_t)(f->glyph[i].y + gy) * f->aw + f->glyph[i].x + gx) * 4;
                    rgba[at + 0] = 255;
                    rgba[at + 1] = 255;
                    rgba[at + 2] = 255;
                    rgba[at + 3] = cov;
                }
            stbtt_FreeBitmap(bm, NULL);
        }
    }
    f->tex = plat_texture_create(f->aw, f->ah, rgba);
    free(rgba);
    if (!f->tex) {
        fprintf(stderr, "hud font: texture upload failed at %d px\n", f->px);
        return 0;
    }
    f->bytes = f->aw * f->ah * 4;
    f->made = 1;
    fprintf(stderr, "hud font: %d px (baked %d) atlas=%dx%d bytes=%d\n", f->px, f->bake,
            f->aw, f->ah, f->bytes);
    (void)ttf_bytes;
    return 1;
}

int hud_font_height(int size)
{
    hf_font *f = &fonts[hf_index(size)];
    if (!f->made && !hf_build(f))
        return 0;
    return f->height;
}

int hud_font_atlas_bytes(int size)
{
    hf_font *f = &fonts[hf_index(size)];
    if (!f->made && !hf_build(f))
        return 0;
    return f->bytes;
}

int hud_font_width(int size, const char *text, int tracking)
{
    hf_font *f = &fonts[hf_index(size)];
    float total = 0;
    if (!text || !*text)
        return 0;
    if (!f->made && !hf_build(f))
        return 0;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        int idx = (*p < HF_FIRST || *p > HF_LAST) ? ('?' - HF_FIRST) : (*p - HF_FIRST);
        total += (float)f->glyph[idx].adv * f->inv;
        if (p[1])
            total += (float)tracking;
    }
    return (int)(total + .5f);
}

void hud_font_draw(int size, int x, int y, const char *text, int tracking,
                   const uint8_t rgba[4])
{
    hf_font *f = &fonts[hf_index(size)];
    float cx = (float)x;
    if (!text || !*text)
        return;
    if (!f->made && !hf_build(f))
        return;
    for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
        int idx = (*p < HF_FIRST || *p > HF_LAST) ? ('?' - HF_FIRST) : (*p - HF_FIRST);
        hf_glyph *g = &f->glyph[idx];
        if (g->w && g->h) {
            float u0 = (float)g->x / (float)f->aw;
            float u1 = (float)(g->x + g->w) / (float)f->aw;
            float v0 = (float)g->y / (float)f->ah;
            float v1 = (float)(g->y + g->h) / (float)f->ah;
            plat_draw_quad(f->tex, cx + (float)g->xoff * f->inv,
                           (float)y + (float)(f->ascent + g->yoff) * f->inv,
                           (float)g->w * f->inv, (float)g->h * f->inv, u0, v0, u1, v1,
                           rgba);
        }
        cx += (float)g->adv * f->inv + (float)tracking;
    }
}
