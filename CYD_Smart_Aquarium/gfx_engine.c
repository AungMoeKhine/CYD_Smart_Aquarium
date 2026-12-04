#include "gfx_engine.h"
#include <math.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define GFX_HOT IRAM_ATTR
#else
#define GFX_HOT
#endif

int g_gfx_w = 320;
int g_gfx_h = 240;

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline void put_px(uint32_t *p, uint32_t c, int a)
{
    if (a >= 256) *p = c;
    else if (a > 0) *p = gfx_mix(*p, c, (uint32_t)a);
}

void GFX_HOT gfx_fill(canvas_t *cv, int x, int y, int w, int h, uint32_t c, int a)
{
    if (w <= 0 || h <= 0 || a <= 0) return;
    int x0 = clampi(x, 0, g_gfx_w);
    int x1 = clampi(x + w, 0, g_gfx_w);
    int y0 = clampi(y, cv->y0, cv->y0 + cv->h);
    int y1 = clampi(y + h, cv->y0, cv->y0 + cv->h);
    if (x0 >= x1 || y0 >= y1) return;
    for (int ry = y0; ry < y1; ry++) {
        uint32_t *row = cv->px + (ry - cv->y0) * g_gfx_w;
        if (a >= 256) {
            for (int rx = x0; rx < x1; rx++) row[rx] = c;
        } else {
            for (int rx = x0; rx < x1; rx++) row[rx] = gfx_mix(row[rx], c, (uint32_t)a);
        }
    }
}

void GFX_HOT gfx_hline(canvas_t *cv, int x0, int x1, int y, uint32_t c, int a)
{
    if (x1 < x0) { int t = x0; x0 = x1; x1 = t; }
    gfx_fill(cv, x0, y, x1 - x0 + 1, 1, c, a);
}

void GFX_HOT gfx_vline(canvas_t *cv, int x, int y0, int y1, uint32_t c, int a)
{
    if (y1 < y0) { int t = y0; y0 = y1; y1 = t; }
    gfx_fill(cv, x, y0, 1, y1 - y0 + 1, c, a);
}

void gfx_rect(canvas_t *cv, int x, int y, int w, int h, uint32_t c, int a)
{
    if (w <= 0 || h <= 0 || a <= 0) return;
    gfx_hline(cv, x, x + w - 1, y, c, a);
    if (h > 1) gfx_hline(cv, x, x + w - 1, y + h - 1, c, a);
    if (h > 2) {
        gfx_vline(cv, x, y + 1, y + h - 2, c, a);
        if (w > 1) gfx_vline(cv, x + w - 1, y + 1, y + h - 2, c, a);
    }
}

void GFX_HOT gfx_line(canvas_t *cv, float x0, float y0, float x1, float y1, float w, uint32_t c, int a)
{
    if (a <= 0 || w <= 0.0f) return;
    float hw = w * 0.5f;
    int xa = (int)floorf((x0 < x1 ? x0 : x1) - hw - 1.0f); if (xa < 0) xa = 0;
    int xb = (int)ceilf((x0 > x1 ? x0 : x1) + hw + 1.0f);  if (xb >= g_gfx_w) xb = g_gfx_w - 1;
    int ya = (int)floorf((y0 < y1 ? y0 : y1) - hw - 1.0f); if (ya < cv->y0) ya = cv->y0;
    int yb = (int)ceilf((y0 > y1 ? y0 : y1) + hw + 1.0f);  if (yb >= cv->y0 + cv->h) yb = cv->y0 + cv->h - 1;
    if (xa > xb || ya > yb) return;

    float dx = x1 - x0, dy = y1 - y0;
    float len2 = dx * dx + dy * dy;
    float inv_len2 = len2 > 1e-6f ? 1.0f / len2 : 0.0f;

    for (int y = ya; y <= yb; y++) {
        uint32_t *row = cv->px + (y - cv->y0) * g_gfx_w;
        float py = (float)y + 0.5f - y0;
        for (int x = xa; x <= xb; x++) {
            float px = (float)x + 0.5f - x0;
            float t = len2 > 1e-6f ? clampf((px * dx + py * dy) * inv_len2, 0.0f, 1.0f) : 0.0f;
            float ex = px - t * dx, ey = py - t * dy;
            float d = gfx_sqrt(ex * ex + ey * ey) - hw;
            if (d < 0.5f) {
                float cov = d <= -0.5f ? 1.0f : (0.5f - d);
                put_px(&row[x], c, (int)(cov * a));
            }
        }
    }
}

void GFX_HOT gfx_disc(canvas_t *cv, float cx, float cy, float r, uint32_t c, int a)
{
    if (a <= 0 || r <= 0.0f) return;
    int xa = (int)floorf(cx - r - 1.0f); if (xa < 0) xa = 0;
    int xb = (int)ceilf(cx + r + 1.0f);  if (xb >= g_gfx_w) xb = g_gfx_w - 1;
    int ya = (int)floorf(cy - r - 1.0f); if (ya < cv->y0) ya = cv->y0;
    int yb = (int)ceilf(cy + r + 1.0f);  if (yb >= cv->y0 + cv->h) yb = cv->y0 + cv->h - 1;
    if (xa > xb || ya > yb) return;

    float r_in = r - 0.5f;
    float r_out = r + 0.5f;
    float r_in2 = r_in > 0.0f ? r_in * r_in : 0.0f;
    float r_out2 = r_out * r_out;

    for (int y = ya; y <= yb; y++) {
        uint32_t *row = cv->px + (y - cv->y0) * g_gfx_w;
        float dy = (float)y + 0.5f - cy;
        float dy2 = dy * dy;
        for (int x = xa; x <= xb; x++) {
            float dx = (float)x + 0.5f - cx;
            float d2 = dx * dx + dy2;
            if (d2 <= r_in2) {
                put_px(&row[x], c, a);
            } else if (d2 < r_out2) {
                float cov = r_out - gfx_sqrt(d2);
                put_px(&row[x], c, (int)(cov * a));
            }
        }
    }
}

void GFX_HOT gfx_ring(canvas_t *cv, float cx, float cy, float r, float w, uint32_t c, int a)
{
    if (a <= 0 || w <= 0.0f || r <= 0.0f) return;
    float hw = w * 0.5f;
    float ro = r + hw + 1.0f;
    int xa = (int)floorf(cx - ro); if (xa < 0) xa = 0;
    int xb = (int)ceilf(cx + ro);  if (xb >= g_gfx_w) xb = g_gfx_w - 1;
    int ya = (int)floorf(cy - ro); if (ya < cv->y0) ya = cv->y0;
    int yb = (int)ceilf(cy + ro);  if (yb >= cv->y0 + cv->h) yb = cv->y0 + cv->h - 1;
    if (xa > xb || ya > yb) return;

    for (int y = ya; y <= yb; y++) {
        uint32_t *row = cv->px + (y - cv->y0) * g_gfx_w;
        float dy = (float)y + 0.5f - cy;
        for (int x = xa; x <= xb; x++) {
            float dx = (float)x + 0.5f - cx;
            float d = fabsf(gfx_sqrt(dx * dx + dy * dy) - r) - hw;
            if (d < 0.5f) {
                float cov = d <= -0.5f ? 1.0f : (0.5f - d);
                put_px(&row[x], c, (int)(cov * a));
            }
        }
    }
}

void GFX_HOT gfx_glow(canvas_t *cv, float cx, float cy, float r, uint32_t c, int a)
{
    if (a <= 0 || r <= 0.0f) return;
    int xa = (int)floorf(cx - r); if (xa < 0) xa = 0;
    int xb = (int)ceilf(cx + r);  if (xb >= g_gfx_w) xb = g_gfx_w - 1;
    int ya = (int)floorf(cy - r); if (ya < cv->y0) ya = cv->y0;
    int yb = (int)ceilf(cy + r);  if (yb >= cv->y0 + cv->h) yb = cv->y0 + cv->h - 1;
    if (xa > xb || ya > yb) return;

    float inv_r = 1.0f / r;
    for (int y = ya; y <= yb; y++) {
        uint32_t *row = cv->px + (y - cv->y0) * g_gfx_w;
        float dy = (float)y + 0.5f - cy;
        for (int x = xa; x <= xb; x++) {
            float dx = (float)x + 0.5f - cx;
            float d = gfx_sqrt(dx * dx + dy * dy) * inv_r;
            if (d < 1.0f) {
                float f = 1.0f - d;
                uint32_t k = (uint32_t)(f * f * (float)a);
                if (k > 0) row[x] = gfx_add(row[x], gfx_scale(c, k));
            }
        }
    }
}

void GFX_HOT gfx_poly(canvas_t *cv, const float *xy, int n, uint32_t c, int a)
{
    if (n < 3 || n > 12 || a <= 0) return;
    float minx = xy[0], maxx = xy[0], miny = xy[1], maxy = xy[1];
    for (int i = 1; i < n; i++) {
        float x = xy[2 * i], y = xy[2 * i + 1];
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
    }
    int xa = (int)floorf(minx - 1.0f); if (xa < 0) xa = 0;
    int xb = (int)ceilf(maxx + 1.0f);  if (xb >= g_gfx_w) xb = g_gfx_w - 1;
    int ya = (int)floorf(miny - 1.0f); if (ya < cv->y0) ya = cv->y0;
    int yb = (int)ceilf(maxy + 1.0f);  if (yb >= cv->y0 + cv->h) yb = cv->y0 + cv->h - 1;
    if (xa > xb || ya > yb) return;

    /* Compute signed area to support either winding */
    float area = 0.0f;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        area += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1];
    }
    float sign = area >= 0.0f ? 1.0f : -1.0f;

    float nx[12], ny[12];
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float ex = xy[2 * j] - xy[2 * i], ey = xy[2 * j + 1] - xy[2 * i + 1];
        float el = gfx_sqrt(ex * ex + ey * ey);
        float inv = el > 1e-6f ? sign / el : 0.0f;
        nx[i] = ey * inv;
        ny[i] = -ex * inv;
    }

    for (int y = ya; y <= yb; y++) {
        uint32_t *row = cv->px + (y - cv->y0) * g_gfx_w;
        float py = (float)y + 0.5f;
        for (int x = xa; x <= xb; x++) {
            float px = (float)x + 0.5f;
            float maxd = -1e9f;
            for (int i = 0; i < n; i++) {
                float d = (px - xy[2 * i]) * nx[i] + (py - xy[2 * i + 1]) * ny[i];
                if (d > maxd) maxd = d;
            }
            if (maxd < 0.5f) {
                float cov = maxd <= -0.5f ? 1.0f : (0.5f - maxd);
                put_px(&row[x], c, (int)(cov * a));
            }
        }
    }
}

void GFX_HOT gfx_tri(canvas_t *cv, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c, int a)
{
    float xy[6] = { x0, y0, x1, y1, x2, y2 };
    gfx_poly(cv, xy, 3, c, a);
}

void GFX_HOT gfx_sprite(canvas_t *cv, float cx, float cy, const uint32_t *px, int sw, int sh,
                        float scale, int flip_x, float cos_yaw, float pitch, float beat, float swing_amp, uint32_t fog_col, uint32_t fog_a)
{
    if (!px || sw <= 0 || sh <= 0 || scale <= 0.05f) return;
    float abs_cy = fabsf(cos_yaw);
    if (abs_cy > 1.0f) abs_cy = 1.0f;
    float squash = 0.24f + 0.76f * abs_cy;
    float scale_x = scale * squash;
    float dw = (float)sw * scale_x;
    float dh = (float)sh * scale;
    if (dw < 1.0f || dh < 1.0f) return;

    float ang = flip_x ? pitch : -pitch;
    float cp = cosf(ang), sp = sinf(ang);
    float hw = dw * 0.5f, hh = dh * 0.5f;
    float turn_bend = (1.0f - abs_cy) * 1.4f;
    float swing_px = (swing_amp + turn_bend) * scale;

    float bw = fabsf(hw * cp) + fabsf(hh * sp) + fabsf(swing_px * sp) + 2.0f;
    float bh = fabsf(hw * sp) + fabsf(hh * cp) + fabsf(swing_px * cp) + 2.0f;

    int xa = (int)floorf(cx - bw); if (xa < 0) xa = 0;
    int xb = (int)ceilf(cx + bw);  if (xb >= g_gfx_w) xb = g_gfx_w - 1;
    int ya = (int)floorf(cy - bh); if (ya < cv->y0) ya = cv->y0;
    int yb = (int)ceilf(cy + bh);  if (yb >= cv->y0 + cv->h) yb = cv->y0 + cv->h - 1;
    if (xa > xb || ya > yb) return;

    /* Precompute per-column tail-swing + turn-bend offset ONCE per sprite */
    int32_t bend_fp[64];
    int n_sw = sw < 64 ? sw : 64;
    float sw_m1 = (float)(sw > 1 ? sw - 1 : 1);
    float inv_scale_x = 1.0f / scale_x;
    float inv_scale_y = 1.0f / scale;
    for (int i = 0; i < n_sw; i++) {
        float u = (float)i / sw_m1;
        /* Keep head & torso steady (u<=0.42); only rear tail gently waves + curves on turn */
        float wave = (u > 0.42f) ? ((u - 0.42f) / 0.58f) : 0.0f;
        float bend_src = wave * wave * (sinf(beat - 2.2f * u) * swing_amp + turn_bend);
        bend_fp[i] = (int32_t)(bend_src * 65536.0f);
    }

    /* Q16.16 fixed-point transforms for zero-float inner pixel loop */
    int32_t cpx_fp = (int32_t)(cp * inv_scale_x * 65536.0f);
    int32_t spx_fp = (int32_t)(sp * inv_scale_x * 65536.0f);
    int32_t cpy_fp = (int32_t)(cp * inv_scale_y * 65536.0f);
    int32_t spy_fp = (int32_t)(sp * inv_scale_y * 65536.0f);
    int32_t sw_half_fp = (sw << 15);
    int32_t sh_half_fp = (sh << 15);
    int32_t cx_fp = (int32_t)(cx * 65536.0f);
    int32_t cy_fp = (int32_t)(cy * 65536.0f);

    for (int y = ya; y <= yb; y++) {
        uint32_t *drow = cv->px + (y - cv->y0) * g_gfx_w;
        int32_t dy = ((y << 16) + 32768 - cy_fp) >> 8; /* Q8.8 */
        int32_t dx_start = ((xa << 16) + 32768 - cx_fp) >> 8; /* Q8.8 */
        int32_t sxf_fp = (dx_start * (cpx_fp >> 8)) + (dy * (spx_fp >> 8)) + sw_half_fp;
        int32_t syf_fp = -(dx_start * (spy_fp >> 8)) + (dy * (cpy_fp >> 8)) + sh_half_fp;

        for (int x = xa; x <= xb; x++, sxf_fp += cpx_fp, syf_fp -= spy_fp) {
            int sx = sxf_fp >> 16;
            if ((unsigned)sx >= (unsigned)sw) continue;
            int sx_dir = flip_x ? (sw - 1 - sx) : sx;
            int sy = (syf_fp - bend_fp[sx_dir]) >> 16;
            if ((unsigned)sy >= (unsigned)sh) continue;

            uint32_t pix = px[sy * sw + sx_dir];
            uint32_t a = (pix >> 24) & 255u;
            if (a == 0) continue;
            uint32_t a256 = a + (a >> 7);
            uint32_t col = pix & 0x00FFFFFFu;
            if (fog_a > 0) col = gfx_mix(col, fog_col, fog_a);
            drow[x] = (a256 >= 256u) ? col : gfx_mix(drow[x], col, a256);
        }
    }
}

void GFX_HOT gfx_pack565(const canvas_t *cv, uint16_t *out, int swap)
{
    static const uint8_t BAYER[4][4] = {
        {  0,  8,  2, 10 },
        { 12,  4, 14,  6 },
        {  3, 11,  1,  9 },
        { 15,  7, 13,  5 }
    };
    for (int r = 0; r < cv->h; r++) {
        const uint32_t *src = cv->px + r * g_gfx_w;
        uint16_t *dst = out + r * g_gfx_w;
        const uint8_t *brow = BAYER[(cv->y0 + r) & 3];
        for (int x = 0; x < g_gfx_w; x++) {
            uint32_t p = src[x];
            int d = brow[x & 3];
            int R = ((int)((p >> 16) & 255) + (d >> 1)); if (R > 255) R = 255;
            int G = ((int)((p >>  8) & 255) + (d >> 2)); if (G > 255) G = 255;
            int B = ((int)( p        & 255) + (d >> 1)); if (B > 255) B = 255;
            uint16_t c565 = (uint16_t)(((R & 0xF8) << 8) | ((G & 0xFC) << 3) | (B >> 3));
            dst[x] = swap ? (uint16_t)((c565 >> 8) | (c565 << 8)) : c565;
        }
    }
}

/* 3x5 bitmaps: row0=bits14..12, row1=11..9, row2=8..6, row3=5..3, row4=2..0 */
static uint16_t glyph_bits(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    switch (ch) {
        case '0': return 0b111101101101111;
        case '1': return 0b010110010010111;
        case '2': return 0b111001111100111;
        case '3': return 0b111001111001111;
        case '4': return 0b101101111001001;
        case '5': return 0b111100111001111;
        case '6': return 0b111100111101111;
        case '7': return 0b111001001010010;
        case '8': return 0b111101111101111;
        case '9': return 0b111101111001111;
        case 'A': return 0b010101111101101;
        case 'B': return 0b110101110101110;
        case 'C': return 0b111100100100111;
        case 'D': return 0b110101101101110;
        case 'E': return 0b111100110100111;
        case 'F': return 0b111100110100100;
        case 'G': return 0b111100101101111;
        case 'H': return 0b101101111101101;
        case 'I': return 0b111010010010111;
        case 'J': return 0b001001001101111;
        case 'K': return 0b101101110101101;
        case 'L': return 0b100100100100111;
        case 'M': return 0b101111111101101;
        case 'N': return 0b101111111111101;
        case 'O': return 0b111101101101111;
        case 'P': return 0b111101111100100;
        case 'Q': return 0b111101101111001;
        case 'R': return 0b111101110101101;
        case 'S': return 0b111100111001111;
        case 'T': return 0b111010010010010;
        case 'U': return 0b101101101101111;
        case 'V': return 0b101101101101010;
        case 'W': return 0b101101111111101;
        case 'X': return 0b101101010101101;
        case 'Y': return 0b101101010010010;
        case 'Z': return 0b111001010100111;
        case ':': return 0b000010000010000;
        case '.': return 0b000000000000010;
        case '-': return 0b000000111000000;
        case '+': return 0b000010111010000;
        case '%': return 0b101001010100101;
        case '/': return 0b001001010100100;
        case '!': return 0b010010010000010;
        default:  return 0;
    }
}

int micro_width(const char *s, int scale)
{
    int n = 0;
    while (s[n]) n++;
    if (n == 0) return 0;
    return (n * 4 - 1) * scale;
}

void GFX_HOT micro_text(canvas_t *cv, int x, int y, const char *s, int scale, uint32_t c, int a)
{
    if (scale < 1 || a <= 0) return;
    if (!gfx_touches(cv, y, y + 5 * scale - 1)) return;
    int cx = x;
    for (; *s; s++, cx += 4 * scale) {
        uint16_t b = glyph_bits(*s);
        if (!b) continue;
        for (int r = 0; r < 5; r++) {
            for (int col = 0; col < 3; col++) {
                if (b & (1 << (14 - (r * 3 + col)))) {
                    gfx_fill(cv, cx + col * scale, y + r * scale, scale, scale, c, a);
                }
            }
        }
    }
}
