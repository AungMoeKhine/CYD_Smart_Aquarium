#pragma once
#include <stdint.h>
#include "gfx_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TOOL_FEED = 0,
    TOOL_TAP,
    TOOL_SIPHON,
    TOOL_SCRAPE,
    TOOL_PRUNE,
    TOOL_COUNT
} tank_tool_t;

typedef enum {
    LIGHT_AUTO = 0,     /* NTP + LDR automatic day / moonlight sleep */
    LIGHT_DAYLIGHT,
    LIGHT_SUNSET,
    LIGHT_MOONLIGHT,
    LIGHT_COUNT
} light_mode_t;

typedef enum {
    SP_FANTAIL = 0,
    SP_ANGELFISH,
    SP_NEON,
    SP_CLOWN,
    SP_CORY,
    SP_BARB,
    SP_YUANBAO,
    SP_SHRIMP,
    SP_OTO,
    SP_AROWANA,
    SP_COUNT
} species_id_t;

typedef enum {
    PACE_1X = 0,        /* Real-Time: algae/clarity evolve naturally over days */
    PACE_24X,           /* Relaxed: 24x (1 hour = 1 tank day) */
    PACE_480X,          /* Fast Demo: 480x quick demonstration */
    PACE_COUNT
} pace_mode_t;

typedef struct {
    uint8_t stock[SP_COUNT];
    uint8_t heater_on;
    uint8_t air_pump_on;
    uint8_t light_mode;       /* light_mode_t */
    uint8_t active_day_light; /* 1=Daylight, 2=Sunset */
    uint8_t pace_mode;        /* pace_mode_t: 0=1X, 1=24X, 2=480X */
} tank_settings_t;

typedef struct {
    float   clarity;
    float   plant_trim;
    uint8_t algae_grid[8][16]; /* 0..100 per cell */
} tank_ecology_t;

void tank_init(const tank_settings_t *initial_settings);
void tank_get_settings(tank_settings_t *out);
void tank_set_ecology(const tank_ecology_t *eco);
void tank_get_ecology(tank_ecology_t *out);
int  tank_ecology_dirty(void);

/* Update environment signals from hardware/NTP */
void tank_set_env(int ntp_synced, int hour24, int minute, int is_ntp_night, int is_room_dark);

/* Step simulation & prepare frame look (call once per frame) */
void tank_frame(uint32_t now_ms);

/* Draw one strip (read-only) */
void tank_strip(canvas_t *cv);

/* Handle touch in screen coordinates (down=1 pressed, down=0 released) */
void tank_touch(int x, int y, int down);

/* Returns 1 once when settings changed and should be saved to NVS */
int tank_settings_dirty(void);

/* Returns 1 when bottom dock needs redraw, and Y coordinate where dock begins */
int tank_dock_dirty(void);
int tank_dock_y(void);

#ifdef __cplusplus
}
#endif
