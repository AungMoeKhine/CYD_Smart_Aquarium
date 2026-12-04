#include "tank_sim.h"
#include "fish_sprites.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define SIM_HOT IRAM_ATTR
#else
#define SIM_HOT
#endif

#define PI          3.14159265f
#define TICK_MS     10
#define MAX_TICKS   300
#define MAX_FISH    24
#define MAX_FOOD    16
#define MAX_WASTE   16
#define MAX_BUBBLES 28
#define MAX_BLADES  12
#define BLADE_SEG   8
#define SPINE_N     10
#define ALGAE_COLS  16
#define ALGAE_ROWS  8

/* Layout constants scaled dynamically from g_gfx_w / g_gfx_h */
#define SC          ((float)g_gfx_h / 240.0f)
#define TOP_BAR_H   22
#define DOCK_H      28
#define HOOD_H      (TOP_BAR_H + 4)
#define WATER_Y     (HOOD_H + (int)(8.0f * SC))
#define SAND_Y      (g_gfx_h - DOCK_H - (int)(16.0f * SC))
#define BASE_Y      (g_gfx_h - DOCK_H)

enum { TAIL_FORK = 0, TAIL_FAN = 1, TAIL_VEIL = 2, TAIL_PADDLE = 3 };
enum {
    MARK_NONE    = 0,
    MARK_STRIPE  = 1,
    MARK_REAR    = 2,
    MARK_BANDS   = 4,
    MARK_FEELERS = 8,
    MARK_SPOTS   = 16,
    MARK_CLOWN   = 32,
    MARK_BARBELS = 64,
    MARK_DIAMOND = 128
};
enum { ZONE_TOP = 0, ZONE_MID = 1, ZONE_BED = 2 };
enum { MODE_SWIM = 0, MODE_REST = 1, MODE_SLEEP = 2, MODE_SCARED = 3 };

typedef struct {
    const char *short_name;
    float len, aspect;
    uint32_t body_mid, body_top, body_bot, fin_col, mark1, mark2;
    uint16_t marks;
    uint8_t nbands, tail_kind;
    float tail_len, dorsal_h, anal_h, side_len, speed;
    uint8_t zone, school;
} species_t;

static const species_t SPECIES[SP_COUNT] = {
    /* 0: Golden Fantail (plump gold-orange body + flowing translucent white-gold silk veil tail) */
    { "FANTAIL", 21.0f, 0.56f, RGB(249, 115, 22), RGB(234, 88, 12), RGB(254, 243, 199),
      RGB(254, 215, 170), RGB(255, 251, 235), RGB(194, 65, 12),
      MARK_NONE, 0, TAIL_VEIL, 0.72f, 1.00f, 0.50f, 0.50f, 15.0f, ZONE_MID, 0 },
    /* 1: Graceful Angelfish (true diamond/triangular body, 3 dark bands, sweeping fins + feelers) */
    { "ANGEL",   22.0f, 0.92f, RGB(226, 232, 240), RGB(148, 163, 184), RGB(248, 250, 252),
      RGB(203, 213, 225), RGB(30, 41, 59), 0,
      MARK_DIAMOND | MARK_BANDS | MARK_FEELERS, 3, TAIL_FAN, 0.45f, 1.90f, 1.40f, 0.25f, 12.5f, ZONE_MID, 0 },
    /* 2: Neon Tetra (sleek silver, glowing electric cyan stripe + vivid red rear) */
    { "NEON",    15.0f, 0.28f, RGB(186, 198, 210), RGB(120, 136, 148), RGB(234, 238, 244),
      RGB(210, 224, 236), RGB(34, 211, 238), RGB(239, 68, 68),
      MARK_STRIPE | MARK_REAR, 0, TAIL_FORK, 0.34f, 0.50f, 0.45f, 0.20f, 25.0f, ZONE_MID, 1 },
    /* 3: Ocellaris Clownfish (bright orange + 3 black-edged white bands) */
    { "CLOWN",   18.0f, 0.44f, RGB(249, 115, 22), RGB(234, 88, 12), RGB(253, 186, 116),
      RGB(251, 146, 60), RGB(255, 255, 255), RGB(15, 23, 42),
      MARK_CLOWN, 3, TAIL_FAN, 0.35f, 0.80f, 0.60f, 0.32f, 17.5f, ZONE_MID, 0 },
    /* 4: Corydoras Catfish (sandy-olive, dark spots, twin barbels, bottom dweller) */
    { "CORY",    18.0f, 0.36f, RGB(184, 170, 146), RGB(130, 118, 98), RGB(228, 218, 198),
      RGB(196, 186, 166), RGB(58, 52, 44), 0,
      MARK_SPOTS | MARK_BARBELS, 0, TAIL_FORK, 0.32f, 0.85f, 0.40f, 0.22f, 12.0f, ZONE_BED, 0 },
    /* 5: Tiger Barb (golden-yellow body, 4 bold black vertical stripes, red fin tips) */
    { "BARB",    17.0f, 0.50f, RGB(250, 204, 21), RGB(202, 138, 4), RGB(254, 240, 138),
      RGB(248, 113, 113), RGB(15, 23, 42), 0,
      MARK_BANDS, 4, TAIL_FORK, 0.36f, 0.90f, 0.55f, 0.25f, 19.0f, ZONE_MID, 0 },
    /* 6: Chinese Yuanbao Goldfish (fat round-bellied fancy goldfish) */
    { "YUANBAO", 21.0f, 0.68f, RGB(249, 115, 22), RGB(234, 88, 12), RGB(255, 255, 255),
      RGB(254, 215, 170), RGB(255, 255, 255), 0,
      MARK_NONE, 0, TAIL_VEIL, 0.48f, 0.85f, 0.45f, 0.45f, 13.5f, ZONE_MID, 0 },
    /* 7: Red Cherry Shrimp (bottom detritus/waste cleaner) */
    { "SHRIMP",  12.0f, 0.55f, RGB(239, 68, 68), RGB(220, 38, 38), RGB(252, 165, 165),
      RGB(248, 113, 113), 0, 0,
      MARK_NONE, 0, TAIL_FAN, 0.30f, 0.30f, 0.20f, 0.20f, 8.0f, ZONE_BED, 0 },
    /* 8: Otocinclus Algae Eater (actively seeks and cleans glass algae) */
    { "OTO",     15.0f, 0.45f, RGB(100, 116, 139), RGB(51, 65, 85), RGB(241, 245, 249),
      RGB(203, 213, 225), 0, 0,
      MARK_NONE, 0, TAIL_FORK, 0.35f, 0.50f, 0.35f, 0.20f, 14.5f, ZONE_MID, 0 },
    /* 9: Super Red Dragon Arowana (majestic crimson surface cruiser) */
    { "AROWANA", 28.0f, 0.36f, RGB(196, 20, 26), RGB(92, 18, 25), RGB(251, 161, 173),
      RGB(220, 38, 38), 0, 0,
      MARK_NONE, 0, TAIL_FAN, 0.30f, 0.55f, 0.55f, 0.30f, 12.5f, ZONE_TOP, 0 },
};

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Safe modulo phase in [0, 2*PI) to prevent ESP32 newlib sinf(>201 rad) slowdown */
static float phase_at(uint32_t now_ms, uint32_t period_ms)
{
    return 2.0f * PI * (float)(now_ms % period_ms) / (float)period_ms;
}

static uint32_t s_rng = 0x13579BDFu;
static uint32_t rnd_u32(void)
{
    uint32_t x = s_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    s_rng = x;
    return x;
}
static float rnd_f(float lo, float hi)
{
    return lo + (hi - lo) * ((float)(rnd_u32() & 0xFFFFu) / 65535.0f);
}

/* --- Simulation State --- */
typedef struct {
    uint8_t kind, mode, lead;
    float x, y, z, vx, vy;
    float yaw, yaw_to, pitch, beat;
    float tx, ty, tz;
    uint32_t timer;
} fish_t;

typedef struct { float x, y, vx, vy; uint8_t active; } food_t;
typedef struct { float x, y, vy; uint8_t active; } waste_t;
typedef struct { float x, y, r, speed, wobble; uint8_t active; } bubble_t;
typedef struct { float x, y, len, w, lean, sway, seed; uint8_t leaf; } blade_t;

typedef struct {
    float x, y, r, h;
    uint8_t kind;
    float yaw, pitch, beat, cos_yaw;
    int facing;
    uint32_t fog_col, fog_a;
    uint32_t body_mid, body_top, body_bot, fin_col, mark1, mark2;
    float sx[SPINE_N], sy[SPINE_N], sr[SPINE_N];
    int ya, yb;
} fish_look_t;

typedef struct {
    float px[BLADE_SEG + 1], py[BLADE_SEG + 1], pw[BLADE_SEG + 1];
    int y0, y1;
    uint32_t col;
} blade_look_t;

static tank_settings_t s_set;
static int s_settings_dirty = 0;
static int s_eco_dirty = 0;
static float s_last_eco_algae = 0.0f;
static float s_last_eco_clarity = 100.0f;

static fish_t   s_fish[MAX_FISH];
static int      s_nfish = 0;
static food_t   s_food[MAX_FOOD];
static waste_t  s_waste[MAX_WASTE];
static bubble_t s_bub[MAX_BUBBLES];
static blade_t  s_blades[MAX_BLADES];
static int      s_nblades = 0;

static tank_tool_t s_tool = TOOL_FEED;
static int         s_menu_open = 0;
static int         s_dock_dirty = 2;
static int         s_finger = 0;
static uint32_t    s_last_ms = 0;
static uint32_t    s_now_ms = 0;

/* Environment & Ecosystem telemetry */
static int   s_ntp_synced = 0, s_hour = 12, s_min = 0;
static int   s_ntp_night = 0, s_room_dark = 0;
static float s_temp = 25.4f;
static float s_o2 = 98.0f;
static float s_clarity = 100.0f;
static float s_algae = 4.0f;
static float s_algae_grid[ALGAE_ROWS][ALGAE_COLS];
static float s_plant_trim = 1.0f;
static float s_water_fx = 0.0f;
static float s_tap_ring_x = 0, s_tap_ring_y = 0, s_tap_ring_t = 0;
static uint32_t s_tap_down_ms = 0, s_last_tap_ms = 0;
static int s_tap_start_x = 0, s_tap_start_y = 0, s_tap_follow = 0;

/* Precomputed Frame Look (Read-Only in tank_strip) */
static struct {
    uint32_t water[480];
    float    surf[480], surf_lo, surf_hi;
    float    sand[480], sand_lo;
    float    ray_x[4], ray_w[4], ray_k[4];
    int      is_moon, is_sunset;
    uint32_t canopy_led;
    fish_look_t  flook[MAX_FISH];
    int          order[MAX_FISH];
    int          nfish;
    blade_look_t blook[MAX_BLADES];
    int          nblades;
    char         top_temp[12], top_o2[12], top_clr[12], top_alg[12];
    char         clock_txt[16];
    char         light_txt[8];
    char         pace_txt[8];
} g_view;

static int is_moon_active(void)
{
    if (s_set.light_mode == LIGHT_MOONLIGHT) return 1;
    if (s_set.light_mode == LIGHT_AUTO) {
        if (s_ntp_synced) return s_ntp_night ? 1 : 0;
        return s_room_dark ? 1 : 0;
    }
    return 0;
}

static int is_sunset_active(void)
{
    if (s_set.light_mode == LIGHT_SUNSET) return 1;
    if (s_set.light_mode == LIGHT_AUTO && !is_moon_active() && s_ntp_synced) {
        return ((s_hour >= 17 && s_hour < 21) || s_hour == 6) ? 1 : 0;
    }
    return 0;
}

static void rebuild_fish_list(void)
{
    s_nfish = 0;
    for (int k = 0; k < SP_COUNT; k++) {
        int lead = s_nfish;
        int cnt = s_set.stock[k];
        for (int n = 0; n < cnt && s_nfish < MAX_FISH; n++) {
            fish_t *f = &s_fish[s_nfish++];
            memset(f, 0, sizeof(*f));
            f->kind = (uint8_t)k;
            f->lead = (uint8_t)(SPECIES[k].school ? lead : (s_nfish - 1));
            f->z = rnd_f(0.15f, 0.80f);
            f->x = rnd_f(32.0f, (float)g_gfx_w - 32.0f);
            if (SPECIES[k].zone == ZONE_BED) {
                f->y = (float)SAND_Y - 10.0f * SC;
                f->mode = MODE_REST;
            } else if (SPECIES[k].zone == ZONE_TOP) {
                f->y = rnd_f((float)WATER_Y + 18.0f * SC, (float)(WATER_Y + SAND_Y) * 0.38f);
                f->mode = MODE_SWIM;
            } else {
                f->y = rnd_f((float)WATER_Y + 24.0f * SC, (float)SAND_Y - 24.0f * SC);
                f->mode = MODE_SWIM;
            }
            f->yaw = (rnd_u32() & 1) ? 0.0f : PI;
            f->yaw_to = f->yaw;
            f->tx = rnd_f(32.0f, (float)g_gfx_w - 32.0f);
            f->ty = f->y;
            f->tz = f->z;
            f->timer = 150 + (rnd_u32() % 300);
        }
    }
}

static void init_plants(void)
{
    s_nblades = 0;
    /* Left & right rock-bed clusters matching fishtank.html */
    static const float pos[12] = {
        0.07f, 0.09f, 0.11f, 0.13f, 0.15f, 0.17f,
        0.83f, 0.85f, 0.87f, 0.89f, 0.91f, 0.93f
    };
    static const float leans[12] = {
        -0.28f, -0.18f, -0.06f, 0.08f, 0.20f, 0.30f,
        -0.26f, -0.14f, -0.04f, 0.08f, 0.18f, 0.28f
    };
    for (int i = 0; i < MAX_BLADES; i++) {
        blade_t *b = &s_blades[s_nblades++];
        b->x = pos[i] * (float)g_gfx_w;
        b->y = (float)SAND_Y + 2.0f * SC;
        b->len = rnd_f(52.0f, 102.0f) * SC;
        b->w = rnd_f(2.4f, 4.2f) * SC;
        b->lean = leans[i];
        b->sway = rnd_f(0.12f, 0.24f);
        b->seed = rnd_f(0.0f, 6.28f);
        b->leaf = (uint8_t)(i % 2);
    }
}

void tank_init(const tank_settings_t *initial_settings)
{
    if (initial_settings) {
        s_set = *initial_settings;
    } else {
        s_set.stock[SP_FANTAIL]   = 1;
        s_set.stock[SP_ANGELFISH] = 1;
        s_set.stock[SP_NEON]      = 3;
        s_set.stock[SP_CLOWN]     = 1;
        s_set.stock[SP_CORY]      = 1;
        s_set.stock[SP_BARB]      = 1;
        s_set.stock[SP_YUANBAO]   = 1;
        s_set.stock[SP_SHRIMP]    = 2;
        s_set.stock[SP_OTO]       = 2;
        s_set.stock[SP_AROWANA]   = 1;
        s_set.heater_on   = 1;
        s_set.air_pump_on = 1;
        s_set.light_mode  = LIGHT_AUTO;
        s_set.active_day_light = LIGHT_DAYLIGHT;
        s_set.pace_mode   = PACE_1X;
    }
    memset(s_food, 0, sizeof(s_food));
    memset(s_waste, 0, sizeof(s_waste));
    memset(s_bub, 0, sizeof(s_bub));
    memset(s_algae_grid, 0, sizeof(s_algae_grid));
    s_algae = 0.0f;
    init_plants();
    rebuild_fish_list();
    s_last_ms = 0;
    s_settings_dirty = 0;
}

void tank_get_settings(tank_settings_t *out)
{
    if (out) *out = s_set;
}

void tank_set_env(int ntp_synced, int hour24, int minute, int is_ntp_night, int is_room_dark)
{
    s_ntp_synced = ntp_synced;
    s_hour = hour24;
    s_min = minute;
    s_ntp_night = is_ntp_night;
    s_room_dark = is_room_dark;
}

int tank_settings_dirty(void)
{
    int d = s_settings_dirty;
    s_settings_dirty = 0;
    return d;
}

int tank_dock_dirty(void)
{
    if (s_dock_dirty > 0) {
        s_dock_dirty--;
        return 1;
    }
    return 0;
}

int tank_dock_y(void)
{
    return BASE_Y;
}

void tank_set_ecology(const tank_ecology_t *eco)
{
    if (!eco) return;
    s_clarity = clampf(eco->clarity, 35.0f, 100.0f);
    s_plant_trim = clampf(eco->plant_trim, 0.50f, 1.0f);
    float sum = 0.0f;
    for (int r = 0; r < ALGAE_ROWS; r++) {
        for (int c = 0; c < ALGAE_COLS; c++) {
            s_algae_grid[r][c] = clampf((float)eco->algae_grid[r][c], 0.0f, 100.0f);
            sum += s_algae_grid[r][c];
        }
    }
    s_algae = sum / (float)(ALGAE_ROWS * ALGAE_COLS);
    s_last_eco_algae = s_algae;
    s_last_eco_clarity = s_clarity;
    s_eco_dirty = 0;
}

void tank_get_ecology(tank_ecology_t *out)
{
    if (!out) return;
    out->clarity = s_clarity;
    out->plant_trim = s_plant_trim;
    for (int r = 0; r < ALGAE_ROWS; r++) {
        for (int c = 0; c < ALGAE_COLS; c++) {
            out->algae_grid[r][c] = (uint8_t)clampf(s_algae_grid[r][c] + 0.5f, 0.0f, 100.0f);
        }
    }
    s_last_eco_algae = s_algae;
    s_last_eco_clarity = s_clarity;
}

int tank_ecology_dirty(void)
{
    if (fabsf(s_algae - s_last_eco_algae) >= 2.0f || fabsf(s_clarity - s_last_eco_clarity) >= 2.0f) {
        s_eco_dirty = 1;
    }
    int d = s_eco_dirty;
    s_eco_dirty = 0;
    return d;
}

static void drop_food(float x, float y)
{
    for (int k = 0; k < 3; k++) {
        for (int i = 0; i < MAX_FOOD; i++) {
            if (!s_food[i].active) {
                s_food[i].active = 1;
                s_food[i].x = clampf(x + rnd_f(-8.0f, 8.0f), 14.0f, (float)g_gfx_w - 14.0f);
                s_food[i].y = clampf(y + rnd_f(-3.0f, 3.0f), (float)WATER_Y + 2.0f, (float)SAND_Y - 10.0f);
                s_food[i].vx = rnd_f(-2.0f, 2.0f);
                s_food[i].vy = rnd_f(4.5f, 7.5f) * SC; /* gentle slow drop so fish have time to catch */
                break;
            }
        }
    }
}

static void startle_fish(float gx, float gy)
{
    s_tap_ring_x = gx;
    s_tap_ring_y = gy;
    s_tap_ring_t = 1.0f;
    for (int i = 0; i < s_nfish; i++) {
        fish_t *f = &s_fish[i];
        if (f->mode == MODE_SLEEP) continue;
        const species_t *sp = &SPECIES[f->kind];
        float dx = f->x - gx, dy = f->y - gy;
        float d = gfx_sqrt(dx * dx + dy * dy);
        if (d < 120.0f * SC && d > 1.0f) {
            f->mode = MODE_SCARED;
            f->tx = clampf(f->x + (dx / d) * 110.0f * SC, 24.0f, (float)g_gfx_w - 24.0f);
            f->ty = clampf(f->y + (dy / d) * 65.0f * SC, (float)WATER_Y + 14.0f, (float)SAND_Y - 14.0f);
            f->vx = (dx / d) * sp->speed * SC * 2.5f;
            f->vy = (dy / d) * sp->speed * SC * 1.5f;
            f->timer = 65;
        }
    }
}

static void attract_fish(float gx, float gy)
{
    for (int i = 0; i < s_nfish; i++) {
        fish_t *f = &s_fish[i];
        if (f->mode == MODE_SLEEP) continue;
        if (f->mode == MODE_SCARED) f->mode = MODE_SWIM;
        /* Keep target slightly spread around finger so fish school around touch */
        float ang = (float)(i * 137 % 360) * (PI / 180.0f);
        float rad = (6.0f + (float)(i % 3) * 6.0f) * SC;
        f->tx = clampf(gx + cosf(ang) * rad, 24.0f, (float)g_gfx_w - 24.0f);
        f->ty = clampf(gy + sinf(ang) * rad * 0.65f, (float)WATER_Y + 14.0f, (float)SAND_Y - 10.0f);
        f->timer = 32;
    }
}

static float pace_multiplier(void)
{
    if (s_set.pace_mode == PACE_24X) return 24.0f;
    if (s_set.pace_mode == PACE_480X) return 480.0f;
    return 1.0f;
}

static void step_tick(float dt)
{
    int moon = is_moon_active();
    float p_mul = pace_multiplier();

    /* Ecosystem drift scaled by simulation pace (1X = real-time days, 24X = hours, 480X = fast demo) */
    float target_temp = s_set.heater_on ? (moon ? 24.8f : 25.4f) : 19.5f;
    float temp_rate = s_set.heater_on ? 0.015f : (0.004f * (p_mul > 10.0f ? 8.0f : (p_mul > 1.5f ? 3.0f : 1.0f)));
    s_temp += (target_temp - s_temp) * temp_rate * dt;
    float target_o2 = s_set.air_pump_on ? 98.0f : 62.0f;
    s_o2 += (target_o2 - s_o2) * 0.02f * dt;
    float algae_rate = (moon ? 0.00004f : 0.00022f) * p_mul * dt;
    float algae_sum = 0.0f;
    for (int r = 0; r < ALGAE_ROWS; r++) {
        for (int c = 0; c < ALGAE_COLS; c++) {
            /* Edges & corners grow algae slightly faster */
            float edge = (c == 0 || c == ALGAE_COLS - 1 || r == ALGAE_ROWS - 1) ? 1.4f : 0.85f;
            s_algae_grid[r][c] = clampf(s_algae_grid[r][c] + algae_rate * edge, 0.0f, 100.0f);
            algae_sum += s_algae_grid[r][c];
        }
    }
    s_algae = algae_sum / (float)(ALGAE_ROWS * ALGAE_COLS);
    s_clarity = clampf(s_clarity - 0.00010f * p_mul * dt, 35.0f, 100.0f);
    if (s_plant_trim < 1.0f) {
        s_plant_trim = clampf(s_plant_trim + 0.00018f * p_mul * dt, 0.50f, 1.0f);
    }
    if (s_water_fx > 0.0f) s_water_fx = clampf(s_water_fx - 0.5f * dt, 0.0f, 1.0f);
    if (s_tap_ring_t > 0.0f) s_tap_ring_t = clampf(s_tap_ring_t - 1.6f * dt, 0.0f, 1.0f);

    /* Air stone bubbles (crisp stream like fishtank.html) */
    if (s_set.air_pump_on && (rnd_u32() % 11) == 0) {
        for (int i = 0; i < MAX_BUBBLES; i++) {
            if (!s_bub[i].active) {
                s_bub[i].active = 1;
                s_bub[i].x = (float)g_gfx_w * 0.80f + rnd_f(-3.0f, 3.0f);
                s_bub[i].y = (float)SAND_Y - 8.0f * SC;
                s_bub[i].r = rnd_f(1.0f, 2.2f) * SC;
                s_bub[i].speed = rnd_f(26.0f, 42.0f) * SC;
                s_bub[i].wobble = rnd_f(0.0f, 6.28f);
                break;
            }
        }
    }
    for (int i = 0; i < MAX_BUBBLES; i++) {
        if (!s_bub[i].active) continue;
        s_bub[i].y -= s_bub[i].speed * dt;
        s_bub[i].x += sinf(s_bub[i].wobble + s_bub[i].y * 0.09f) * 6.0f * dt;
        if (s_bub[i].y <= (float)WATER_Y + 2.0f) s_bub[i].active = 0;
    }

    for (int i = 0; i < MAX_FOOD; i++) {
        if (!s_food[i].active) continue;
        s_food[i].x += s_food[i].vx * dt;
        s_food[i].y += s_food[i].vy * dt;
        if (s_food[i].y >= (float)SAND_Y - 2.0f) s_food[i].active = 0;
    }

    /* Fish waste settles gently onto sand bed */
    for (int i = 0; i < MAX_WASTE; i++) {
        if (!s_waste[i].active) continue;
        if (s_waste[i].y < (float)SAND_Y + 2.0f * SC) {
            s_waste[i].y += s_waste[i].vy * dt;
        }
    }
    uint32_t waste_period = (s_set.pace_mode == PACE_480X) ? 180u : (s_set.pace_mode == PACE_24X ? 900u : 6000u);
    if (!moon && (rnd_u32() % waste_period) == 0 && s_nfish > 0) {
        int fi = (int)(rnd_u32() % (uint32_t)s_nfish);
        for (int i = 0; i < MAX_WASTE; i++) {
            if (!s_waste[i].active) {
                s_waste[i].active = 1;
                s_waste[i].x = s_fish[fi].x;
                s_waste[i].y = s_fish[fi].y + 2.0f * SC;
                s_waste[i].vy = 10.0f * SC;
                break;
            }
        }
    }

    for (int i = 0; i < s_nfish; i++) {
        fish_t *f = &s_fish[i];
        const species_t *sp = &SPECIES[f->kind];

        if (moon) {
            f->mode = MODE_SLEEP;
            float sleep_y = (float)SAND_Y - (10.0f + (float)(i % 4) * 5.0f) * SC;
            f->ty = sleep_y;
            if (f->timer == 0) {
                f->tx = clampf(f->x + rnd_f(-20.0f, 20.0f), 28.0f, (float)g_gfx_w - 28.0f);
                f->timer = 200 + (rnd_u32() % 250);
            } else {
                f->timer--;
            }
        } else {
            if (f->mode == MODE_SLEEP) f->mode = (sp->zone == ZONE_BED) ? MODE_REST : MODE_SWIM;
            if (f->mode == MODE_SCARED) {
                if (f->timer > 0) {
                    f->timer--;
                } else {
                    f->mode = (sp->zone == ZONE_BED) ? MODE_REST : MODE_SWIM;
                }
            }
            if (f->mode != MODE_SCARED) {

            int best_food = -1;
            float best_d2 = 1e9f;
            for (int k = 0; k < MAX_FOOD; k++) {
                if (!s_food[k].active) continue;
                float dx = s_food[k].x - f->x, dy = s_food[k].y - f->y;
                float d2 = dx * dx + dy * dy;
                if (d2 < best_d2) { best_d2 = d2; best_food = k; }
            }

            if (best_food >= 0) {
                f->tx = s_food[best_food].x;
                f->ty = s_food[best_food].y;
                if (best_d2 < 64.0f * SC * SC) {
                    s_food[best_food].active = 0;
                    s_clarity = clampf(s_clarity - 0.15f, 35.0f, 100.0f);
                    /* Spawn a waste pellet shortly after eating */
                    for (int w = 0; w < MAX_WASTE; w++) {
                        if (!s_waste[w].active) {
                            s_waste[w].active = 1;
                            s_waste[w].x = f->x;
                            s_waste[w].y = f->y + 3.0f * SC;
                            s_waste[w].vy = 9.0f * SC;
                            break;
                        }
                    }
                }
            } else if (f->kind == SP_SHRIMP) {
                /* Shrimp cleans 80% of bottom waste (w % 5 != 0) & caps clarity at 80%; owner handles the last 20% */
                int best_w = -1;
                float bw_d2 = 1e9f;
                for (int w = 0; w < MAX_WASTE; w++) {
                    if (!s_waste[w].active || (w % 5) == 0) continue;
                    float dx = s_waste[w].x - f->x, dy = s_waste[w].y - f->y;
                    float d2 = dx * dx + dy * dy;
                    if (d2 < bw_d2) { bw_d2 = d2; best_w = w; }
                }
                if (best_w >= 0) {
                    f->tx = s_waste[best_w].x;
                    f->ty = (float)SAND_Y - 4.0f * SC;
                    if (bw_d2 < 144.0f * SC * SC) {
                        s_waste[best_w].active = 0;
                        if (s_clarity < 80.0f) {
                            s_clarity = clampf(s_clarity + 0.4f, 35.0f, 80.0f);
                        }
                    }
                } else if (f->timer == 0) {
                    /* Hang around left or right plant/rock clusters when no waste is nearby */
                    int right_cluster = (rnd_u32() & 1);
                    f->tx = (right_cluster ? rnd_f(0.78f, 0.94f) : rnd_f(0.06f, 0.22f)) * (float)g_gfx_w;
                    f->ty = (float)SAND_Y - rnd_f(3.0f, 16.0f) * SC;
                    f->tz = rnd_f(0.15f, 0.70f);
                    f->timer = 160 + (rnd_u32() % 240);
                } else {
                    f->timer--;
                }
            } else if (s_temp < 21.5f && f->kind != SP_SHRIMP) {
                /* Cold water (< 21.5C): fish huddle sluggishly near the heater on the left */
                if (f->timer == 0) {
                    f->tx = clampf(16.0f * SC + rnd_f(4.0f, 52.0f) * SC, 22.0f, (float)g_gfx_w - 22.0f);
                    f->ty = rnd_f((float)WATER_Y + 14.0f * SC, (float)WATER_Y + (float)(SAND_Y - WATER_Y) * 0.55f);
                    f->tz = rnd_f(0.15f, 0.55f);
                    f->timer = 120 + (rnd_u32() % 180);
                } else {
                    f->timer--;
                }
            } else if (f->kind == SP_OTO) {
                /* Otocinclus seeks cells >24% and grazes down to 20% (4% hysteresis prevents edge-lock) */
                int best_r = -1, best_c = -1;
                float max_alg = 24.0f;
                for (int r = 0; r < ALGAE_ROWS; r++) {
                    for (int c = 0; c < ALGAE_COLS; c++) {
                        if (s_algae_grid[r][c] > max_alg) {
                            max_alg = s_algae_grid[r][c];
                            best_r = r; best_c = c;
                        }
                    }
                }
                if (best_r >= 0) {
                    float cw = (float)g_gfx_w / (float)ALGAE_COLS;
                    float ch = (float)(SAND_Y - WATER_Y) / (float)ALGAE_ROWS;
                    float raw_x = ((float)best_c + 0.5f) * cw;
                    float raw_y = (float)WATER_Y + ((float)best_r + 0.5f) * ch;
                    f->tx = clampf(raw_x, 22.0f, (float)g_gfx_w - 22.0f);
                    f->ty = clampf(raw_y, (float)WATER_Y + 12.0f * SC, (float)SAND_Y - 6.0f * SC);
                    float dx_a = f->tx - f->x, dy_a = f->ty - f->y;
                    if (dx_a * dx_a + dy_a * dy_a < 260.0f * SC * SC) {
                        s_algae_grid[best_r][best_c] = clampf(s_algae_grid[best_r][best_c] - 2.2f * dt * (p_mul > 10.0f ? 4.0f : 1.0f), 20.0f, 100.0f);
                    }
                } else if (f->timer == 0) {
                    f->tx = rnd_f(28.0f, (float)g_gfx_w - 28.0f);
                    f->ty = rnd_f((float)WATER_Y + 24.0f * SC, (float)SAND_Y - 16.0f * SC);
                    f->tz = rnd_f(0.10f, 0.65f);
                    f->timer = 140 + (rnd_u32() % 200);
                } else {
                    f->timer--;
                }
            } else {
                if (f->timer == 0) {
                    if (sp->school && f->lead != i && (rnd_u32() % 5) != 0) {
                        fish_t *ld = &s_fish[f->lead];
                        f->tx = clampf(ld->x + rnd_f(-48.0f, 48.0f) * SC, 26.0f * SC, (float)g_gfx_w - 26.0f * SC);
                        f->ty = clampf(ld->y + rnd_f(-26.0f, 26.0f) * SC, (float)WATER_Y + 14.0f * SC, (float)SAND_Y - 14.0f * SC);
                        f->tz = clampf(ld->z + rnd_f(-0.22f, 0.22f), 0.1f, 0.85f);
                        f->timer = 55 + (rnd_u32() % 75);
                    } else {
                        /* Explore full tank width, favoring outer left/right edges on 1/3 of picks */
                        if ((rnd_u32() % 3) == 0) {
                            f->tx = (rnd_u32() & 1)
                                ? rnd_f(26.0f * SC, (float)g_gfx_w * 0.30f)
                                : rnd_f((float)g_gfx_w * 0.70f, (float)g_gfx_w - 26.0f * SC);
                        } else {
                            f->tx = rnd_f(26.0f * SC, (float)g_gfx_w - 26.0f * SC);
                        }
                        if (s_o2 < 75.0f && sp->zone != ZONE_BED) {
                            /* Low O2: fish swim near surface for air */
                            f->ty = rnd_f((float)WATER_Y + 8.0f * SC, (float)WATER_Y + 28.0f * SC);
                        } else if (sp->zone == ZONE_BED) {
                            f->ty = (float)SAND_Y - rnd_f(6.0f, 16.0f) * SC;
                        } else if (sp->zone == ZONE_TOP) {
                            f->ty = rnd_f((float)WATER_Y + 14.0f * SC, (float)(WATER_Y + SAND_Y) * 0.45f);
                        } else {
                            f->ty = rnd_f((float)WATER_Y + 14.0f * SC, (float)SAND_Y - 14.0f * SC);
                        }
                        f->tz = rnd_f(0.12f, 0.84f);
                        f->timer = 140 + (rnd_u32() % 220);
                    }
                } else {
                    f->timer--;
                }
            }
            } /* end if (f->mode != MODE_SCARED) */
        }

        float dx = f->tx - f->x, dy = f->ty - f->y;
        float dist = gfx_sqrt(dx * dx + dy * dy);
        int chasing = (!moon && s_food[0].active + s_food[1].active + s_food[2].active > 0);
        if (!chasing && !moon) {
            for (int k = 3; k < MAX_FOOD; k++) { if (s_food[k].active) { chasing = 1; break; } }
        }
        float cold_mul = (s_temp < 22.0f) ? 0.45f : 1.0f;
        float turn_mul = 0.58f + 0.42f * fabsf(cosf(f->yaw));
        float mode_mul = (f->mode == MODE_SLEEP) ? 0.20f
                       : (f->mode == MODE_SCARED ? 2.80f
                       : (chasing ? 1.85f : (s_tap_follow ? 1.45f : cold_mul)));
        float max_v = sp->speed * SC * mode_mul * turn_mul;
        float steer = (f->mode == MODE_SCARED) ? 5.5f : (s_tap_follow ? 3.0f : (chasing ? 3.2f : 1.5f));
        if (dist > 5.0f) {
            float desire_vx = (dx / dist) * max_v;
            float desire_vy = (dy / dist) * max_v * ((chasing || s_tap_follow || f->mode == MODE_SCARED) ? 0.85f : 0.68f);
            f->vx += (desire_vx - f->vx) * steer * dt;
            f->vy += (desire_vy - f->vy) * steer * dt;
        } else {
            f->vx *= (1.0f - 1.2f * dt);
            f->vy *= (1.0f - 1.8f * dt);
            /* Keep swimming fish gliding continuously instead of parking/looking stuck at target */
            if (f->mode == MODE_SWIM && !chasing && !s_tap_follow && f->timer > 12) {
                f->timer = 12;
            }
        }
        f->x = clampf(f->x + f->vx * dt, 22.0f, (float)g_gfx_w - 22.0f);
        f->y = clampf(f->y + f->vy * dt, (float)WATER_Y + 12.0f * SC, (float)SAND_Y - 6.0f * SC);
        f->z += (f->tz - f->z) * 0.6f * dt;

        if (fabsf(f->vx) > 2.5f) {
            f->yaw_to = (f->vx >= 0.0f) ? 0.0f : PI;
        }
        float dyaw = f->yaw_to - f->yaw;
        while (dyaw > PI) dyaw -= 2.0f * PI;
        while (dyaw < -PI) dyaw += 2.0f * PI;
        f->yaw += dyaw * 6.5f * dt;

        float target_pitch = clampf(atan2f(f->vy, fabsf(f->vx) + 5.0f * SC), -0.48f, 0.48f);
        if (f->mode == MODE_SLEEP) target_pitch = 0.0f;
        f->pitch += (target_pitch - f->pitch) * 5.0f * dt;
        float spd_ratio = gfx_sqrt(f->vx * f->vx + f->vy * f->vy) / (sp->speed * SC + 0.1f);
        f->beat += (f->mode == MODE_SLEEP ? 0.45f : (0.9f + 2.0f * spd_ratio)) * 2.0f * PI * dt;
        if (f->beat > 20.0f * PI) f->beat -= 20.0f * PI;
    }
}

void tank_frame(uint32_t now_ms)
{
    if (s_last_ms == 0) s_last_ms = now_ms;
    uint32_t elapsed = now_ms - s_last_ms;
    uint32_t ticks = elapsed / TICK_MS;
    if (ticks > MAX_TICKS) ticks = MAX_TICKS;
    if (ticks > 0) {
        s_last_ms += ticks * TICK_MS;
        for (uint32_t t = 0; t < ticks; t++) step_tick(TICK_MS * 0.001f);
    }
    s_now_ms = now_ms;

    int moon = is_moon_active();
    int sunset = is_sunset_active();
    g_view.is_moon = moon;
    g_view.is_sunset = sunset;
    g_view.canopy_led = moon ? RGB(56, 139, 253) : (sunset ? RGB(249, 115, 22) : RGB(103, 232, 249));

    /* Luminous fishtank.html water gradient */
    uint32_t wtop = moon ? RGB(10, 24, 56) : (sunset ? RGB(165, 92, 68) : RGB(34, 174, 238));
    uint32_t wbot = moon ? RGB(4, 10, 24)  : (sunset ? RGB(22, 34, 66)  : RGB(10, 72, 162));
    uint32_t murk_a = (uint32_t)((100.0f - s_clarity) * 1.4f);
    for (int y = 0; y < g_gfx_h; y++) {
        int t = 0;
        if (SAND_Y > WATER_Y) t = (int)(clampf((float)(y - WATER_Y) / (float)(SAND_Y - WATER_Y), 0.0f, 1.0f) * 256.0f);
        uint32_t c = gfx_mix(wtop, wbot, (uint32_t)t);
        if (murk_a > 0) c = gfx_mix(c, RGB(58, 72, 46), murk_a);
        g_view.water[y] = c;
    }

    float p1 = phase_at(now_ms, 3400), p2 = phase_at(now_ms, 5100);
    float wave_mul = s_set.air_pump_on ? 1.0f : 0.16f; /* Calm gentle surface when air pump is OFF */
    g_view.surf_lo = 1e9f; g_view.surf_hi = -1e9f;
    for (int x = 0; x < g_gfx_w; x++) {
        float sy = (float)WATER_Y + (sinf(p1 + (float)x * 0.045f) * 1.5f * SC + sinf(p2 - (float)x * 0.025f) * 0.9f * SC) * wave_mul;
        g_view.surf[x] = sy;
        if (sy < g_view.surf_lo) g_view.surf_lo = sy;
        if (sy > g_view.surf_hi) g_view.surf_hi = sy;
    }

    g_view.sand_lo = 1e9f;
    for (int x = 0; x < g_gfx_w; x++) {
        float sy = (float)SAND_Y + sinf((float)x * 0.022f) * 2.5f * SC + cosf((float)x * 0.055f) * 1.0f * SC;
        g_view.sand[x] = sy;
        if (sy < g_view.sand_lo) g_view.sand_lo = sy;
    }

    float pr = phase_at(now_ms, 9000);
    for (int i = 0; i < 4; i++) {
        g_view.ray_x[i] = (0.15f + 0.23f * (float)i) * (float)g_gfx_w + sinf(pr + (float)i * 1.7f) * 12.0f * SC;
        g_view.ray_w[i] = (16.0f + 4.0f * sinf(pr * 2.0f + (float)i)) * SC;
        g_view.ray_k[i] = moon ? 16.0f : (sunset ? 30.0f : 32.0f);
    }

    float sway = phase_at(now_ms, 7854);
    g_view.nblades = s_nblades;
    for (int i = 0; i < s_nblades; i++) {
        const blade_t *b = &s_blades[i];
        blade_look_t *l = &g_view.blook[i];
        float len = b->len * s_plant_trim;
        float seg = len / BLADE_SEG;
        float x = b->x, y = b->y;
        l->y0 = (int)y; l->y1 = (int)y;
        l->col = moon ? RGB(18, 66, 56) : (b->leaf ? RGB(22, 163, 74) : RGB(16, 132, 68));
        for (int s = 0; s <= BLADE_SEG; s++) {
            float u = (float)s / BLADE_SEG;
            l->px[s] = x; l->py[s] = y;
            l->pw[s] = fmaxf(0.9f, b->w * (1.0f - 0.60f * u));
            if ((int)y < l->y0) l->y0 = (int)y;
            float curve = b->lean * (0.4f + 0.9f * u) + b->sway * (u * u) * sinf(sway + b->seed - (float)s * 0.42f);
            x += seg * sinf(curve);
            y -= seg * cosf(curve);
            if (y < (float)WATER_Y + 4.0f * SC) y = (float)WATER_Y + 4.0f * SC;
        }
        l->y0 -= (int)(5.0f * SC);
        l->y1 += (int)(3.0f * SC);
    }

    g_view.nfish = s_nfish;
    for (int i = 0; i < s_nfish; i++) {
        const fish_t *f = &s_fish[i];
        const species_t *sp = &SPECIES[f->kind];
        fish_look_t *fl = &g_view.flook[i];
        float scale = (1.0f - 0.34f * f->z) * SC;
        float L = sp->len * scale;
        float H = L * sp->aspect;
        float cy = cosf(f->yaw);
        fl->x = f->x; fl->y = f->y; fl->r = L; fl->h = H;
        fl->kind = f->kind;
        fl->yaw = f->yaw; fl->pitch = f->pitch; fl->beat = f->beat;
        fl->cos_yaw = cy;
        fl->facing = (cy >= 0.0f) ? 1 : -1;

        uint32_t fog = g_view.water[(int)clampf(f->y, 0.0f, (float)(g_gfx_h - 1))];
        uint32_t fa = (uint32_t)(f->z * 85.0f + (moon ? 75.0f : 0.0f));
        if (fa > 195) fa = 195;
        fl->fog_col = fog;
        fl->fog_a   = fa;
        fl->r       = scale; /* store sprite scale */
        fl->y       = f->y;  /* smooth glide with zero vertical hopping */
        fl->h       = (f->mode == MODE_SLEEP || f->kind == SP_SHRIMP) ? 0.35f : 1.35f;
        fl->body_mid = gfx_mix(sp->body_mid, fog, fa);
        fl->body_top = gfx_mix(sp->body_top, fog, fa);
        fl->body_bot = gfx_mix(sp->body_bot, fog, fa);
        fl->fin_col  = gfx_mix(sp->fin_col,  fog, fa);
        fl->mark1    = gfx_mix(sp->mark1,    fog, fa);
        fl->mark2    = gfx_mix(sp->mark2,    fog, fa);

        const fish_sprite_t *spr = &FISH_SPRITES[f->kind];
        float hw = (float)spr->w * scale * 0.5f;
        float hh = (float)spr->h * scale * 0.5f;
        float swing_px = fl->h * scale;
        float bh = fabsf(hw * sinf(fl->pitch)) + fabsf(hh * cosf(fl->pitch)) + swing_px + 4.0f;
        fl->ya = (int)floorf(fl->y - bh);
        fl->yb = (int)ceilf(fl->y + bh);
        g_view.order[i] = i;
    }
    for (int i = 1; i < s_nfish; i++) {
        int key = g_view.order[i], j = i - 1;
        while (j >= 0 && s_fish[g_view.order[j]].z < s_fish[key].z) {
            g_view.order[j + 1] = g_view.order[j];
            j--;
        }
        g_view.order[j + 1] = key;
    }

    snprintf(g_view.top_temp, sizeof(g_view.top_temp), "%.1fC", s_temp);
    snprintf(g_view.top_o2,   sizeof(g_view.top_o2),   "O2:%d%%", (int)s_o2);
    snprintf(g_view.top_clr,  sizeof(g_view.top_clr),  "CLR:%d%%", (int)s_clarity);
    snprintf(g_view.top_alg,  sizeof(g_view.top_alg),  "ALG:%d%%", (int)s_algae);
    if (s_ntp_synced) snprintf(g_view.clock_txt, sizeof(g_view.clock_txt), "%02d:%02d", s_hour, s_min);
    else snprintf(g_view.clock_txt, sizeof(g_view.clock_txt), "--:--");

    const char *lm = "AUTO";
    if (s_set.light_mode == LIGHT_DAYLIGHT) lm = "DAY";
    else if (s_set.light_mode == LIGHT_SUNSET) lm = "SUN";
    else if (s_set.light_mode == LIGHT_MOONLIGHT) lm = "MOON";
    else if (moon) lm = "SLEEP";
    snprintf(g_view.light_txt, sizeof(g_view.light_txt), "%s", lm);

    const char *pm = (s_set.pace_mode == PACE_24X) ? "24X" : (s_set.pace_mode == PACE_480X ? "480X" : "1X");
    snprintf(g_view.pace_txt, sizeof(g_view.pace_txt), "%s", pm);
}

/* --- Read-Only Strip Drawing --- */
static inline int grain(int x, int y)
{
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
    h ^= h >> 13; h *= 0x5bd1e995u;
    return (int)((h >> 24) & 31);
}

static void SIM_HOT draw_background(canvas_t *cv)
{
    int s_lo = (int)floorf(g_view.surf_lo) - 1;
    int s_hi = (int)ceilf(g_view.surf_hi) + 1;
    int sand_lo = (int)floorf(g_view.sand_lo) - 1;

    for (int r = 0; r < cv->h; r++) {
        int y = cv->y0 + r;
        uint32_t *row = cv->px + r * g_gfx_w;

        if (y < TOP_BAR_H) {
            for (int x = 0; x < g_gfx_w; x++) row[x] = RGB(12, 19, 34);
            continue;
        }
        if (y < HOOD_H) {
            uint32_t c = (y >= HOOD_H - 2) ? g_view.canopy_led : RGB(24, 34, 52);
            for (int x = 0; x < g_gfx_w; x++) row[x] = c;
            continue;
        }
        if (y >= BASE_Y) {
            for (int x = 0; x < g_gfx_w; x++) row[x] = RGB(12, 19, 34);
            continue;
        }

        uint32_t wc = g_view.water[y];
        uint32_t air = RGB(16, 28, 46);
        if (y < s_lo) {
            for (int x = 0; x < g_gfx_w; x++) row[x] = air;
            continue;
        }
        if (y <= s_hi) {
            for (int x = 0; x < g_gfx_w; x++) {
                float d = (float)y + 0.5f - g_view.surf[x];
                uint32_t c = gfx_mix(air, wc, (uint32_t)(clampf(d, 0.0f, 1.0f) * 256.0f));
                if (d > -0.5f && d < 3.0f) {
                    float k = d < 0.0f ? (d + 0.5f) * 2.0f : 1.0f - d / 3.0f;
                    c = gfx_add(c, gfx_scale(g_view.canopy_led, (uint32_t)(k * 95.0f)));
                }
                row[x] = c;
            }
        } else {
            for (int x = 0; x < g_gfx_w; x++) row[x] = wc;
        }

        /* Light rays */
        float d_ray = (float)y - (float)WATER_Y;
        float deep = (float)(SAND_Y - WATER_Y) + 12.0f * SC;
        if (d_ray >= 0.0f && d_ray <= deep) {
            float f = 1.0f - d_ray / deep;
            uint32_t ray_c = g_view.is_moon ? RGB(100, 145, 220) : RGB(180, 232, 255);
            for (int i = 0; i < 4; i++) {
                float k = g_view.ray_k[i] * f * f;
                float cx = g_view.ray_x[i] + d_ray * 0.25f;
                float hw = g_view.ray_w[i] + d_ray * 0.08f;
                float inv_hw = (hw > 0.1f) ? (1.0f / hw) : 0.0f;
                int xa = (int)ceilf(cx - hw); if (xa < 0) xa = 0;
                int xb = (int)floorf(cx + hw); if (xb >= g_gfx_w) xb = g_gfx_w - 1;
                for (int x = xa; x <= xb; x++) {
                    float a = k * (1.0f - fabsf((float)x - cx) * inv_hw);
                    if (a > 0.0f) row[x] = gfx_add(row[x], gfx_scale(ray_c, (uint32_t)a));
                }
            }
        }

        /* Sand bed */
        if (y >= sand_lo) {
            for (int x = 0; x < g_gfx_w; x++) {
                float d = (float)y + 0.5f - g_view.sand[x];
                if (d > 0.0f) {
                    int g = grain(x, y);
                    uint32_t sc = g_view.is_moon ? RGB(64 + g / 2, 66 + g / 2, 74 + g / 2)
                                                 : RGB(168 + g, 148 + g, 112 + g / 2);
                    row[x] = (d < 1.0f) ? gfx_mix(row[x], sc, (uint32_t)(d * 256.0f)) : sc;
                }
            }
        }

        /* Rimless glass side edge */
        row[0] = gfx_add(row[0], RGB(45, 70, 90));
        row[g_gfx_w - 1] = gfx_add(row[g_gfx_w - 1], RGB(45, 70, 90));
    }
}

static void draw_rocks_and_equipment(canvas_t *cv)
{
    /* Natural faceted river stones on left & right corners (sitting in sand) */
    int ry = SAND_Y + (int)(6.0f * SC);
    if (gfx_touches(cv, ry - (int)(20.0f * SC), ry + (int)(8.0f * SC))) {
        uint32_t r1 = g_view.is_moon ? RGB(34, 42, 56)  : RGB(72, 82, 96);
        uint32_t r2 = g_view.is_moon ? RGB(48, 58, 76)  : RGB(104, 116, 132);
        uint32_t r3 = g_view.is_moon ? RGB(26, 32, 44)  : RGB(58, 66, 78);

        /* Left rock cluster */
        float lx = (float)g_gfx_w * 0.11f, fy = (float)ry;
        float stoneL1[10] = {
            lx - 22.0f * SC, fy,
            lx - 17.0f * SC, fy - 12.0f * SC,
            lx - 3.0f  * SC, fy - 16.0f * SC,
            lx + 14.0f * SC, fy - 9.0f  * SC,
            lx + 21.0f * SC, fy
        };
        float stoneL1_hi[8] = {
            lx - 14.0f * SC, fy - 10.0f * SC,
            lx - 3.0f  * SC, fy - 15.0f * SC,
            lx + 9.0f  * SC, fy - 9.0f  * SC,
            lx - 4.0f  * SC, fy - 6.0f  * SC
        };
        float stoneL2[8] = {
            lx - 26.0f * SC, fy + 2.0f * SC,
            lx - 22.0f * SC, fy - 7.0f * SC,
            lx - 10.0f * SC, fy - 8.0f * SC,
            lx - 4.0f  * SC, fy + 2.0f * SC
        };
        gfx_poly(cv, stoneL1, 5, r1, 250);
        gfx_poly(cv, stoneL1_hi, 4, r2, 190);
        gfx_poly(cv, stoneL2, 4, r3, 250);

        /* Right rock cluster */
        float rx = (float)g_gfx_w * 0.89f;
        float stoneR1[10] = {
            rx - 20.0f * SC, fy,
            rx - 12.0f * SC, fy - 11.0f * SC,
            rx + 4.0f  * SC, fy - 15.0f * SC,
            rx + 18.0f * SC, fy - 9.0f  * SC,
            rx + 23.0f * SC, fy
        };
        float stoneR1_hi[8] = {
            rx - 10.0f * SC, fy - 9.0f  * SC,
            rx + 4.0f  * SC, fy - 14.0f * SC,
            rx + 13.0f * SC, fy - 8.0f  * SC,
            rx + 1.0f  * SC, fy - 5.0f  * SC
        };
        float stoneR2[8] = {
            rx + 5.0f  * SC, fy + 2.0f * SC,
            rx + 12.0f * SC, fy - 7.0f * SC,
            rx + 23.0f * SC, fy - 6.0f * SC,
            rx + 27.0f * SC, fy + 2.0f * SC
        };
        gfx_poly(cv, stoneR1, 5, r1, 250);
        gfx_poly(cv, stoneR1_hi, 4, r2, 190);
        gfx_poly(cv, stoneR2, 4, r3, 250);
    }

    /* Slim glass-tube Heater on left (subtle soft red coil & glow matching fishtank.html) */
    int hx = (int)(14.0f * SC), hy = WATER_Y + (int)(10.0f * SC), hw = (int)(5.0f * SC), hh = (int)(74.0f * SC);
    if (gfx_touches(cv, hy - 4, hy + hh + (int)(15.0f * SC))) {
        gfx_fill(cv, hx, hy, hw, hh, RGB(24, 34, 52), 185);
        gfx_rect(cv, hx, hy, hw, hh, RGB(148, 163, 184), 190);
        if (s_set.heater_on) {
            /* Clearly visible yet soft warm-red coil + gentle glow */
            gfx_glow(cv, (float)hx + hw * 0.5f, (float)(hy + hh * 0.52f), 10.0f * SC, RGB(235, 55, 40), 68);
            int step = (int)(4.0f * SC); if (step < 3) step = 3;
            for (int cy = hy + (int)(16.0f * SC); cy < hy + hh - (int)(10.0f * SC); cy += step) {
                gfx_fill(cv, hx + 1, cy, hw - 2, 2, RGB(245, 90, 55), 215);
            }
            gfx_disc(cv, (float)hx + hw * 0.5f, (float)hy + 4.0f * SC, 1.8f * SC, RGB(248, 60, 60), 256);
        } else {
            int step = (int)(4.0f * SC); if (step < 3) step = 3;
            for (int cy = hy + (int)(16.0f * SC); cy < hy + hh - (int)(10.0f * SC); cy += step) {
                gfx_fill(cv, hx + 1, cy, hw - 2, 1, RGB(60, 72, 90), 150);
            }
            gfx_disc(cv, (float)hx + hw * 0.5f, (float)hy + 4.0f * SC, 1.6f * SC, RGB(71, 85, 105), 220);
        }
    }

    /* Air stone on right sand */
    int ax = (int)((float)g_gfx_w * 0.80f), ay = SAND_Y - (int)(6.0f * SC);
    int ar = (int)ceilf(8.0f * SC) + 2;
    if (gfx_touches(cv, ay - ar, ay + ar)) {
        gfx_fill(cv, ax - (int)(5.0f * SC), ay, (int)(10.0f * SC), (int)(6.0f * SC), RGB(100, 116, 139), 256);
        if (s_set.air_pump_on) {
            gfx_glow(cv, (float)ax, (float)ay, 8.0f * SC, RGB(103, 232, 249), 95);
        }
    }
}

static void SIM_HOT draw_fish(canvas_t *cv, const fish_look_t *fl)
{
    if (!gfx_touches(cv, fl->ya, fl->yb)) return;
    const fish_sprite_t *spr = &FISH_SPRITES[fl->kind];
    /* fishtank.html SVGs face LEFT by default, so flip_x = 1 when swimming RIGHT */
    int flip_x = (fl->facing > 0) ? 1 : 0;
    gfx_sprite(cv, fl->x, fl->y, spr->px, spr->w, spr->h, fl->r, flip_x, fl->cos_yaw, fl->pitch, fl->beat, fl->h, fl->fog_col, fl->fog_a);
}

static void draw_chip(canvas_t *cv, int x, int y, int h, const char *txt, int sc, uint32_t fg, uint32_t bg, uint32_t border)
{
    int tw = micro_width(txt, sc);
    int w = tw + 6 * sc;
    gfx_fill(cv, x, y, w, h, bg, 256);
    gfx_rect(cv, x, y, w, h, border, 256);
    micro_text(cv, x + 3 * sc, y + (h - 5 * sc) / 2, txt, sc, fg, 256);
}

static void draw_ui(canvas_t *cv)
{
    int tsc = (g_gfx_w >= 460) ? 2 : 1;
    if (gfx_touches(cv, 0, TOP_BAR_H - 1)) {
        /* Glowing cyan LED status dot */
        gfx_disc(cv, 7 * tsc, TOP_BAR_H / 2, 2.5f * SC, g_view.canopy_led, 256);

        int chip_h = 5 * tsc + 6;
        int cy = (TOP_BAR_H - chip_h) / 2;
        if (cy < 1) cy = 1;

        /* Left telemetry pills with clean spacing & color coding */
        const char *ltxt[4] = { g_view.top_temp, g_view.top_o2, g_view.top_clr, g_view.top_alg };
        const uint32_t lcol[4] = {
            (s_temp < 21.5f) ? RGB(248, 113, 113) : RGB(251, 191, 36),
            (s_o2 < 75.0f)   ? RGB(248, 113, 113) : RGB(103, 232, 249),
            RGB(96, 165, 250),
            (s_algae > 40.0f) ? RGB(251, 191, 36) : RGB(74, 222, 128)
        };
        int lx = 14 * tsc;
        for (int i = 0; i < 4; i++) {
            int w = micro_width(ltxt[i], tsc) + 6 * tsc;
            uint32_t bdr = ((i == 0 && s_temp < 21.5f) || (i == 1 && s_o2 < 75.0f)) ? RGB(248, 113, 113) : RGB(48, 64, 92);
            draw_chip(cv, lx, cy, chip_h, ltxt[i], tsc, lcol[i], RGB(22, 32, 50), bdr);
            lx += w + 3 * tsc;
        }

        /* Right status pills: PACE | LIGHT | CLOCK */
        int cw = micro_width(g_view.clock_txt, tsc) + 6 * tsc;
        int lw = micro_width(g_view.light_txt, tsc) + 6 * tsc;
        int pw = micro_width(g_view.pace_txt, tsc) + 6 * tsc;
        uint32_t pc = (s_set.pace_mode == PACE_480X) ? RGB(248, 113, 113) : (s_set.pace_mode == PACE_24X ? RGB(251, 191, 36) : RGB(56, 189, 248));

        int rx = g_gfx_w - 3 * tsc - cw;
        draw_chip(cv, rx, cy, chip_h, g_view.clock_txt, tsc, RGB(226, 232, 240), RGB(22, 32, 50), RGB(48, 64, 92));
        rx -= lw + 3 * tsc;
        draw_chip(cv, rx, cy, chip_h, g_view.light_txt, tsc, g_view.canopy_led, RGB(22, 32, 50), RGB(48, 64, 92));
        rx -= pw + 3 * tsc;
        draw_chip(cv, rx, cy, chip_h, g_view.pace_txt, tsc, pc, RGB(22, 32, 50), pc);
    }

    if (gfx_touches(cv, BASE_Y, g_gfx_h - 1)) {
        static const char *LABELS[6] = { "FEED", "TAP", "SIPHN", "SCRAP", "PRUNE", "MENU" };
        int bw = g_gfx_w / 6;
        for (int i = 0; i < 6; i++) {
            int bx = i * bw + 2, by = BASE_Y + 3, w = bw - 4, h = DOCK_H - 6;
            int active = (i < 5 && (int)s_tool == i) || (i == 5 && s_menu_open);
            uint32_t bg = active ? RGB(2, 132, 199) : RGB(24, 34, 52);
            gfx_fill(cv, bx, by, w, h, bg, 256);
            gfx_rect(cv, bx, by, w, h, active ? RGB(103, 232, 249) : RGB(71, 85, 105), 256);
            int bsc = (micro_width(LABELS[i], tsc) <= w - 4 && 5 * tsc <= h - 4) ? tsc : 1;
            int tw = micro_width(LABELS[i], bsc);
            micro_text(cv, bx + (w - tw) / 2, by + (h - 5 * bsc) / 2, LABELS[i], bsc, RGB(248, 250, 252), 256);
        }
    }

    if (s_menu_open) {
        int mx = 8, my = TOP_BAR_H + 4, mw = g_gfx_w - 16, mh = BASE_Y - TOP_BAR_H - 8;
        if (gfx_touches(cv, my, my + mh)) {
            gfx_fill(cv, mx, my, mw, mh, RGB(12, 19, 34), 242);
            gfx_rect(cv, mx, my, mw, mh, RGB(56, 189, 248), 256);
            micro_text(cv, mx + 8, my + 5, "AQUARIUM CONTROLS", tsc, RGB(103, 232, 249), 256);
            micro_text(cv, mx + mw - 12 * tsc, my + 5, "X", tsc, RGB(248, 113, 113), 256);

            int col_w = (mw - 20) / 2;
            int top_pad = 12 + 5 * tsc;
            int left_rh = (mh - top_pad - 4) / 5;
            char b1[20], b2[20], b3[20], b4[20];
            snprintf(b1, sizeof(b1), "HEATER: %s", s_set.heater_on ? "ON" : "OFF");
            snprintf(b2, sizeof(b2), "O2 PUMP: %s", s_set.air_pump_on ? "ON" : "OFF");
            snprintf(b3, sizeof(b3), "LIGHT: %s", g_view.light_txt);
            snprintf(b4, sizeof(b4), "PACE: %s", g_view.pace_txt);
            const char *acts[5] = { "WATER CHG", b1, b2, b3, b4 };
            const uint32_t aborder[5] = {
                RGB(56, 189, 248),
                s_set.heater_on ? RGB(248, 113, 113) : RGB(71, 85, 105),
                s_set.air_pump_on ? RGB(34, 211, 238) : RGB(71, 85, 105),
                g_view.canopy_led,
                RGB(148, 163, 184)
            };
            for (int r = 0; r < 5; r++) {
                int ry = my + top_pad + r * left_rh;
                gfx_fill(cv, mx + 6, ry, col_w, left_rh - 4, RGB(24, 34, 52), 256);
                gfx_rect(cv, mx + 6, ry, col_w, left_rh - 4, aborder[r], 256);
                int rsc = (micro_width(acts[r], tsc) <= col_w - 10 && 5 * tsc <= left_rh - 6) ? tsc : 1;
                micro_text(cv, mx + 12, ry + (left_rh - 4 - 5 * rsc) / 2, acts[r], rsc, RGB(241, 245, 249), 256);
            }

            int right_rh = (mh - top_pad - 4) / SP_COUNT;
            int rx = mx + 14 + col_w;
            char buf[24];
            for (int sp = 0; sp < SP_COUNT; sp++) {
                int ry = my + top_pad + sp * right_rh;
                int bh = right_rh - 2;
                gfx_fill(cv, rx, ry, col_w, bh, RGB(24, 34, 52), 256);
                gfx_rect(cv, rx, ry, col_w, bh, RGB(48, 64, 92), 256);
                snprintf(buf, sizeof(buf), "%s: %d", SPECIES[sp].short_name, s_set.stock[sp]);
                int rsc = (micro_width(buf, tsc) <= col_w - 34 && 5 * tsc <= bh - 4) ? tsc : 1;
                int ty_r = ry + (bh - 5 * rsc) / 2;
                micro_text(cv, rx + 5, ty_r, buf, rsc, RGB(241, 245, 249), 256);
                /* Distinct - and + button boxes */
                gfx_fill(cv, rx + col_w - 28, ry + 1, 12, bh - 2, RGB(55, 26, 32), 256);
                gfx_fill(cv, rx + col_w - 14, ry + 1, 12, bh - 2, RGB(20, 55, 38), 256);
                micro_text(cv, rx + col_w - 24, ty_r, "-", rsc, RGB(248, 113, 113), 256);
                micro_text(cv, rx + col_w - 10, ty_r, "+", rsc, RGB(74, 222, 128), 256);
            }
        }
    }
}

void SIM_HOT tank_strip(canvas_t *cv)
{
    draw_background(cv);

    for (int i = 0; i < g_view.nblades; i++) {
        const blade_look_t *bl = &g_view.blook[i];
        if (!gfx_touches(cv, bl->y0, bl->y1)) continue;
        for (int s = 0; s < BLADE_SEG; s++) {
            gfx_line(cv, bl->px[s], bl->py[s], bl->px[s + 1], bl->py[s + 1], bl->pw[s], bl->col, 235);
        }
    }

    draw_rocks_and_equipment(cv);

    for (int i = 0; i < g_view.nfish; i++) {
        draw_fish(cv, &g_view.flook[g_view.order[i]]);
    }

    for (int i = 0; i < MAX_BUBBLES; i++) {
        if (s_bub[i].active) {
            int by0 = (int)floorf(s_bub[i].y - s_bub[i].r - 3.0f);
            int by1 = (int)ceilf(s_bub[i].y + s_bub[i].r + 3.0f);
            if (gfx_touches(cv, by0, by1)) {
                gfx_ring(cv, s_bub[i].x, s_bub[i].y, s_bub[i].r, 1.0f, RGB(224, 242, 254), 195);
            }
        }
    }
    for (int i = 0; i < MAX_FOOD; i++) {
        if (s_food[i].active) {
            int fy0 = (int)floorf(s_food[i].y - 2.0f * SC - 2.0f);
            int fy1 = (int)ceilf(s_food[i].y + 2.0f * SC + 2.0f);
            if (gfx_touches(cv, fy0, fy1)) {
                gfx_disc(cv, s_food[i].x, s_food[i].y, 2.0f * SC, RGB(217, 119, 6), 256);
            }
        }
    }
    for (int i = 0; i < MAX_WASTE; i++) {
        if (s_waste[i].active) {
            int wy0 = (int)floorf(s_waste[i].y - 2.0f * SC - 2.0f);
            int wy1 = (int)ceilf(s_waste[i].y + 2.0f * SC + 2.0f);
            if (gfx_touches(cv, wy0, wy1)) {
                gfx_line(cv, s_waste[i].x - 1.8f * SC, s_waste[i].y,
                             s_waste[i].x + 1.8f * SC, s_waste[i].y + 0.8f * SC,
                             1.6f * SC, RGB(82, 62, 42), 235);
            }
        }
    }

    if (s_tap_ring_t > 0.0f) {
        float rr = (1.0f - s_tap_ring_t) * 26.0f * SC + 4.0f;
        if (gfx_touches(cv, (int)(s_tap_ring_y - rr - 2), (int)(s_tap_ring_y + rr + 2))) {
            gfx_ring(cv, s_tap_ring_x, s_tap_ring_y, rr, 1.4f, RGB(224, 242, 254), (int)(s_tap_ring_t * 220.0f));
        }
    }

    /* 2D Spatial Glass Algae Film (only scrubbed patches clear!) */
    int tank_h = SAND_Y - WATER_Y;
    if (tank_h > 0) {
        int cw = (g_gfx_w + ALGAE_COLS - 1) / ALGAE_COLS;
        int ch = (tank_h + ALGAE_ROWS - 1) / ALGAE_ROWS;
        for (int r = 0; r < ALGAE_ROWS; r++) {
            int cy0 = WATER_Y + r * ch;
            int cell_h = (cy0 + ch <= SAND_Y) ? ch : (SAND_Y - cy0);
            if (cell_h <= 0 || !gfx_touches(cv, cy0, cy0 + cell_h - 1)) continue;
            for (int c = 0; c < ALGAE_COLS; c++) {
                float val = s_algae_grid[r][c];
                if (val > 2.0f) {
                    int cx0 = c * cw;
                    int cell_w = (cx0 + cw <= g_gfx_w) ? cw : (g_gfx_w - cx0);
                    int alpha = (int)(val * 1.15f);
                    if (alpha > 110) alpha = 110;
                    gfx_fill(cv, cx0, cy0, cell_w, cell_h, RGB(44, 102, 42), alpha);
                }
            }
        }
    }
    if (s_water_fx > 0.01f) gfx_fill(cv, 0, WATER_Y, g_gfx_w, SAND_Y - WATER_Y, RGB(56, 189, 248), (int)(s_water_fx * 95.0f));

    draw_ui(cv);
}

void tank_touch(int x, int y, int down)
{
    int new_tap = (down && !s_finger);
    int released = (!down && s_finger);
    s_finger = down;
    if (released) {
        if (s_tool == TOOL_TAP && !s_menu_open && !s_tap_follow) {
            startle_fish((float)s_tap_start_x, (float)s_tap_start_y);
        }
        s_tap_follow = 0;
        return;
    }
    if (!down) return;

    if (!s_menu_open && y > HOOD_H && y < BASE_Y) {
        if (s_tool == TOOL_SCRAPE) {
            int tank_h = SAND_Y - WATER_Y;
            if (tank_h > 0) {
                float cw = (float)g_gfx_w / (float)ALGAE_COLS;
                float ch = (float)tank_h / (float)ALGAE_ROWS;
                float r2 = (26.0f * SC) * (26.0f * SC);
                float sum = 0.0f;
                for (int r = 0; r < ALGAE_ROWS; r++) {
                    float cy = (float)WATER_Y + ((float)r + 0.5f) * ch;
                    for (int c = 0; c < ALGAE_COLS; c++) {
                        float cx = ((float)c + 0.5f) * cw;
                        float dx = cx - (float)x, dy = cy - (float)y;
                        if (dx * dx + dy * dy <= r2) {
                            s_algae_grid[r][c] = clampf(s_algae_grid[r][c] - 28.0f, 0.0f, 100.0f);
                        }
                        sum += s_algae_grid[r][c];
                    }
                }
                s_algae = sum / (float)(ALGAE_ROWS * ALGAE_COLS);
            }
            s_tap_ring_x = (float)x; s_tap_ring_y = (float)y; s_tap_ring_t = 0.55f;
            return;
        }
        if (s_tool == TOOL_SIPHON) {
            float r2 = (32.0f * SC) * (32.0f * SC);
            for (int i = 0; i < MAX_WASTE; i++) {
                if (!s_waste[i].active) continue;
                float dx = s_waste[i].x - (float)x, dy = s_waste[i].y - (float)y;
                if (dx * dx + dy * dy <= r2) s_waste[i].active = 0;
            }
            s_clarity = clampf(s_clarity + 2.0f, 35.0f, 100.0f);
            s_eco_dirty = 1;
            s_tap_ring_x = (float)x; s_tap_ring_y = (float)y; s_tap_ring_t = 0.55f;
            return;
        }
        if (s_tool == TOOL_TAP) {
            if (new_tap) {
                s_tap_down_ms = s_now_ms;
                s_tap_start_x = x;
                s_tap_start_y = y;
                s_tap_follow = 0;
                if ((s_now_ms - s_last_tap_ms) < 420) {
                    /* Quick tap-tap: fish dart away immediately */
                    startle_fish((float)x, (float)y);
                }
                s_last_tap_ms = s_now_ms;
            } else {
                int dx_m = x - s_tap_start_x, dy_m = y - s_tap_start_y;
                if (dx_m < 0) dx_m = -dx_m;
                if (dy_m < 0) dy_m = -dy_m;
                if (s_tap_follow || (dx_m + dy_m) > 8 || (s_now_ms - s_tap_down_ms) >= 180) {
                    s_tap_follow = 1;
                    attract_fish((float)x, (float)y);
                    s_tap_ring_x = (float)x; s_tap_ring_y = (float)y; s_tap_ring_t = 0.45f;
                }
            }
            return;
        }
    }

    if (!new_tap) return;

    /* Tap Top-Right Pace/Light badge directly to cycle Pace (1X / 24X / 480X) */
    if (y < TOP_BAR_H && x >= g_gfx_w / 2) {
        s_set.pace_mode = (uint8_t)((s_set.pace_mode + 1) % PACE_COUNT);
        s_settings_dirty = 1;
        return;
    }

    if (y >= BASE_Y) {
        int idx = x / (g_gfx_w / 6);
        if (idx < 0) idx = 0;
        if (idx > 5) idx = 5;
        if (idx == 5) {
            s_menu_open = !s_menu_open;
        } else {
            s_tool = (tank_tool_t)idx;
            s_menu_open = 0;
        }
        s_dock_dirty = 2;
        return;
    }

    if (s_menu_open) {
        int mx = 8, my = TOP_BAR_H + 4, mw = g_gfx_w - 16, mh = BASE_Y - TOP_BAR_H - 8;
        if (x < mx || x > mx + mw || y < my || y > my + mh || (x > mx + mw - 24 && y < my + 20)) {
            s_menu_open = 0;
            s_dock_dirty = 2;
            return;
        }
        int tsc = (g_gfx_w >= 460) ? 2 : 1;
        int col_w = (mw - 20) / 2;
        int top_pad = 12 + 5 * tsc;
        if (x < mx + 10 + col_w) {
            int left_rh = (mh - top_pad - 4) / 5;
            int r = (y - (my + top_pad)) / left_rh;
            if (r == 0) { s_clarity = clampf(s_clarity + 30.0f, 0.0f, 100.0f); s_water_fx = 1.0f; s_eco_dirty = 1; }
            else if (r == 1) { s_set.heater_on = !s_set.heater_on; s_settings_dirty = 1; }
            else if (r == 2) { s_set.air_pump_on = !s_set.air_pump_on; s_settings_dirty = 1; }
            else if (r == 3) {
                s_set.light_mode = (uint8_t)((s_set.light_mode + 1) % LIGHT_COUNT);
                if (s_set.light_mode == LIGHT_DAYLIGHT || s_set.light_mode == LIGHT_SUNSET) {
                    s_set.active_day_light = s_set.light_mode;
                }
                s_settings_dirty = 1;
            } else if (r == 4) {
                s_set.pace_mode = (uint8_t)((s_set.pace_mode + 1) % PACE_COUNT);
                s_settings_dirty = 1;
            }
        } else if (x >= mx + 14 + col_w) {
            int right_rh = (mh - top_pad - 4) / SP_COUNT;
            int r = (y - (my + top_pad)) / right_rh;
            int rx = mx + 14 + col_w;
            if (r >= 0 && r < SP_COUNT) {
                if (x >= rx + col_w - 29 && x < rx + col_w - 15) {
                    if (s_set.stock[r] > 0) { s_set.stock[r]--; rebuild_fish_list(); s_settings_dirty = 1; }
                } else if (x >= rx + col_w - 15) {
                    int total = 0; for (int k = 0; k < SP_COUNT; k++) total += s_set.stock[k];
                    if (total < MAX_FISH) { s_set.stock[r]++; rebuild_fish_list(); s_settings_dirty = 1; }
                }
            }
        }
        return;
    }

    if (y > HOOD_H && y < BASE_Y) {
        if (s_tool == TOOL_FEED) drop_food((float)x, (float)y);
        else if (s_tool == TOOL_PRUNE) {
            s_plant_trim = clampf(s_plant_trim - 0.12f, 0.50f, 1.0f);
            s_tap_ring_x = (float)x; s_tap_ring_y = (float)y; s_tap_ring_t = 0.55f;
            s_eco_dirty = 1;
        }
    }
}
