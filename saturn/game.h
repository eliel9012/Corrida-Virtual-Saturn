/* Shared by every module: video, 3D world, race rules, sound and records. */
#ifndef CORRIDA_GAME_H
#define CORRIDA_GAME_H

#include <stdbool.h>
#include <stdint.h>

#include <yaul.h>

#include "generated/tracks.h"

#define SCREEN_W 320
#define SCREEN_H 224
#define CENTER_X 160

#ifndef LAPS
#define LAPS 3
#endif
#define RIVALS 5
#define CARS (RIVALS + 1)
#define ROAD_HALF 168                   /* world units; 16 units = 1 metre */
#define SAMPLE_MASK (TRACK_SAMPLE_COUNT - 1)

#define RGB5(r, g, b) ((uint16_t)(0x8000 | (b) << 10 | (g) << 5 | (r)))

/* ---- gfx.c: VDP1 polygons, the VDP2 text layer above them and the sky behind them ---- */

typedef enum {
        T_CLEAR, T_INK, T_WHITE, T_YELLOW, T_GREY, T_RED, T_CYAN, T_GREEN,
        T_FIRE = 16,                    /* gradients of 16 colours, top to bottom */
        T_ICE = 32
} text_color_t;

void gfx_init(void);
void gfx_begin(void);
void gfx_end(void);
void gfx_quad(uint16_t c, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3);
void gfx_mesh(uint16_t c, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3);
void gfx_rect(uint16_t c, int x, int y, int w, int h);
void gfx_clear(int y);                  /* from line y down */
void gfx_logo(void);
void gfx_sky(uint16_t top, uint16_t horizon, uint16_t ground, int y);
uint16_t gfx_mix(uint16_t a, uint16_t b, int k);        /* k of 32 parts of b */

void text_clear(void);
void text_erase(int x, int y, int w, int h);
int text_width(const char *s, int scale);
int text_put(int x, int y, const char *s, text_color_t c, int scale);
void text_center(int y, const char *s, text_color_t c, int scale);
void text_right(int x, int y, const char *s, text_color_t c, int scale);
void text_dot(int x, int y, text_color_t c);

/* ---- race.c ---- */

typedef struct {
        int32_t dist;                   /* samples since the start line, 16.16 */
        int32_t speed;                  /* 24.8, about 100 at full speed */
        int32_t lane;                   /* world units from the centre, 24.8; positive = right */
        int32_t steer;                  /* -256 .. 256 */
        int32_t aim;                    /* rivals: lane they want */
        uint16_t color, accent;
} car_t;

typedef struct {
        car_t car[CARS];                /* 0 = player */
        int32_t boost, boost_max;       /* 24.8 */
        int32_t ticks, lap_ticks, best_lap;
        int lap, place;
        int bump;                       /* ticks left of the shake after a hit */
        bool drifting, boosting, drafting, offroad, finished;
} race_t;

extern race_t race;
extern int car_index, track_index;

void race_track_load(void);             /* curves and headings of the chosen track */
int race_curve(int sample);             /* turn per sample, 65536 = full circle; positive = right */
int race_heading(int sample);
void race_reset(void);
void race_tick(uint16_t pad);           /* 1/60 s */

/* ---- world.c ---- */

void world_track_load(void);
void world_draw(bool cars);
void world_showroom(int car, int angle);

/* ---- sound.c ---- */

void sound_init(void);
void sound_engine(int speed, bool on);
void sound_skid(bool on);
void sound_beep(bool high);
void sound_tick(void);
void sound_music(bool on);

/* ---- save.c ---- */

typedef struct {
        char magic[4];
        int32_t best_race[TRACK_COUNT]; /* ticks, 0 = none */
        int32_t best_lap[TRACK_COUNT];
} save_t;

extern save_t save;

void save_init(void);
void save_write(void);

#endif
