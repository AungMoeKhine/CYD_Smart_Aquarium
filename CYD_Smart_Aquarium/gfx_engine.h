#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Runtime screen dimensions set from tft.width() / tft.height() after tft.init() */
extern int g_gfx_w;
extern int g_gfx_h;

#define GFX_MAX_W     480
#define GFX_STRIP_H   20

typedef struct {
    uint32_t *px;   /* g_gfx_w * h pixels, 0x00RRGGBB, row by row */
    int y0;         /* first screen row of the strip */
    int h;          /* rows in the strip */
} canvas_t;

#define RGB(r, g, b) ((uint32_t)((((r) & 255) << 16) | (((g) & 255) << 8) | ((b) & 255)))

static inline uint32_t gfx_mix(uint32_t d, uint32_t s, uint32_t a)
{
    uint32_t ia = 256 - a;
    uint32_t rb = ((s & 0xFF00FFu) * a + (d & 0xFF00FFu) * ia) >> 8;
    uint32_t g  = ((s & 0x00FF00u) * a + (d & 0x00FF00u) * ia) >> 8;
    return (rb & 0xFF00FFu) | (g & 0x00FF00u);
}

static inline uint32_t gfx_scale(uint32_t c, uint32_t a)
{
    return ((((c & 0xFF00FFu) * a) >> 8) & 0xFF00FFu) | ((((c & 0x00FF00u) * a) >> 8) & 0x00FF00u);
}

static inline uint32_t gfx_add(uint32_t d, uint32_t s)
{
    uint32_t t = (d & 0x7F7F7Fu) + (s & 0x7F7F7Fu);
    uint32_t sum = t ^ ((d ^ s) & 0x808080u);
    uint32_t ovf = ((d & s) | ((d | s) & t)) & 0x808080u;
    return sum | ((ovf >> 7) * 0xFFu);
}

static inline float gfx_sqrt(float x)
{
    if (x <= 0.0f) return 0.0f;
    union { float f; uint32_t i; } u;
    u.f = x;
    u.i = 0x5f3759dfu - (u.i >> 1);
    float y = u.f;
    y = y * (1.5f - 0.5f * x * y * y);
    return x * y;
}

static inline int gfx_touches(const canvas_t *cv, int ya, int yb)
{
    return yb >= cv->y0 && ya < cv->y0 + cv->h;
}

void gfx_fill(canvas_t *cv, int x, int y, int w, int h, uint32_t c, int a);
void gfx_hline(canvas_t *cv, int x0, int x1, int y, uint32_t c, int a);
void gfx_vline(canvas_t *cv, int x, int y0, int y1, uint32_t c, int a);
void gfx_rect(canvas_t *cv, int x, int y, int w, int h, uint32_t c, int a);

void gfx_line(canvas_t *cv, float x0, float y0, float x1, float y1, float w, uint32_t c, int a);
void gfx_ring(canvas_t *cv, float cx, float cy, float r, float w, uint32_t c, int a);
void gfx_disc(canvas_t *cv, float cx, float cy, float r, uint32_t c, int a);
void gfx_glow(canvas_t *cv, float cx, float cy, float r, uint32_t c, int a);
void gfx_tri(canvas_t *cv, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c, int a);
void gfx_poly(canvas_t *cv, const float *xy, int n, uint32_t c, int a);
void gfx_sprite(canvas_t *cv, float cx, float cy, const uint32_t *px, int sw, int sh,
                float scale, int flip_x, float cos_yaw, float pitch, float beat, float swing_amp, uint32_t fog_col, uint32_t fog_a);

/* Pack 0x00RRGGBB strip to RGB565 with 4x4 ordered dither.
 * Use swap=0 when tft.setSwapBytes(true) is active on AMK_CYD_Universal_TFT::pushImage */
void gfx_pack565(const canvas_t *cv, uint16_t *out, int swap);

/* 3x5 pixel font */
int  micro_width(const char *s, int scale);
void micro_text(canvas_t *cv, int x, int y, const char *s, int scale, uint32_t c, int a);

#ifdef __cplusplus
}
#endif
