/* Screens, pad and heads-up display. */
#include <stdio.h>
#include <string.h>

#include "game.h"

#ifdef SCRIPT                           /* test builds play a script instead of reading the pad: tools/emu_test.py */
#include "script.h"
#endif

typedef enum {
        ST_COPYRIGHT, ST_TITLE, ST_CAR, ST_TRACK, ST_COUNTDOWN, ST_RACE, ST_PAUSE, ST_RESULT
} state_t;

#define OK (PERIPHERAL_DIGITAL_START | PERIPHERAL_DIGITAL_A | PERIPHERAL_DIGITAL_C)
#define BEAT 50                         /* ticks between 3, 2 and 1 */

static state_t _state;
static volatile uint32_t _vblanks;
static uint32_t _seen;
static int _rate = 60;                  /* TV fields per second */
static int _time;                       /* ticks in this screen */
static int _choice;
static uint16_t _pad, _down;            /* held now, just pressed */
static bool _new_race, _new_lap;

static const char *const _track_notes[TRACK_COUNT] = { "Litoral, curvas abertas", "Subidas longas e frio", "Deserto ao entardecer" };

static void
vblank_out(void *work __unused)
{
        _vblanks++;
        smpc_peripheral_intback_issue();
}

static void
pad_read(void)
{
        static uint16_t before;
        smpc_peripheral_digital_t pad;

        smpc_peripheral_process();
        smpc_peripheral_digital_port(1, &pad);
        _pad = pad.connected ? pad.pressed.raw : 0;
#ifdef SCRIPT
        _pad = script_pad(_vblanks, _state == ST_RACE);
#endif
        _down |= _pad & ~before;
        before = _pad;
}

static const char *
clock_text(char *to, int32_t ticks)
{
        const int hundredths = ticks % 60 * 100 / 60;

        (void)sprintf(to, "%ld:%02ld.%02d", (long)(ticks / 3600), (long)(ticks / 60 % 60), hundredths);
        return to;
}

/* ---- heads-up display: each field is redrawn only when its text changes ---- */

typedef struct {
        int16_t x, y, w;                /* box; w < 0 = text ends at x */
        uint8_t color, scale;
        char now[24];
} field_t;

enum { F_PLACE, F_LAP, F_TIME, F_BEST, F_SPEED, F_NOTE, F_BIG, FIELDS };

static field_t _field[FIELDS] = {
        [F_PLACE] = { 18, 10, 76, T_FIRE, 2, "" },
        [F_LAP] = { 18, 37, 76, T_WHITE, 1, "" },
        [F_TIME] = { 194, 12, -80, T_WHITE, 1, "" },
        [F_BEST] = { 194, 26, -96, T_CYAN, 1, "" },
        [F_SPEED] = { 270, 182, -70, T_ICE, 2, "" },
        [F_NOTE] = { 0, 44, 0, T_YELLOW, 1, "" },
        [F_BIG] = { 0, 78, 0, T_FIRE, 3, "" }
};

static void
field_set(int i, const char *text)
{
        field_t *f = &_field[i];

        if (strcmp(f->now, text) == 0) {
                return;
        }
        (void)strncpy(f->now, text, sizeof(f->now) - 1);
        if (f->w == 0) {
                text_erase(f->scale > 1 ? 40 : 100, f->y - 1, f->scale > 1 ? 240 : 120, 13 * f->scale + 4);
                text_center(f->y, text, f->color, f->scale);
        } else if (f->w < 0) {
                text_erase(f->x + f->w, f->y - 1, 4 - f->w, 13 * f->scale + 4);
                text_right(f->x, f->y, text, f->color, f->scale);
        } else {
                text_erase(f->x - 1, f->y - 1, f->w, 13 * f->scale + 4);
                (void)text_put(f->x, f->y, text, f->color, f->scale);
        }
}

static void
map_point(int sample, int cx, int cy, int size, int *x, int *y)
{
        const track_point_t *p = &g_tracks[track_index].points[sample & SAMPLE_MASK];

        *x = cx - p->x * size / 7200;           /* mirrored like the road, so left is left */
        *y = cy - p->z * size / 7200;
}

static void
map_draw(int cx, int cy, int size)
{
        int x, y;

        for (int pass = 0; pass < 2; pass++) {
                for (int i = 0; i < TRACK_SAMPLE_COUNT; i++) {
                        map_point(i, cx, cy, size, &x, &y);
                        if (pass == 0) {
                                text_dot(x + 1, y + 1, T_INK);
                                text_dot(x - 1, y, T_INK);
                        } else {
                                text_dot(x, y, T_WHITE);
                        }
                }
        }
        map_point(0, cx, cy, size, &x, &y);
        text_dot(x, y - 2, T_RED);
        text_dot(x, y, T_RED);
        text_dot(x, y + 2, T_RED);
}

static void
hud_open(void)
{
        text_clear();
        for (int i = 0; i < FIELDS; i++) {
                _field[i].now[0] = '\0';
        }
        map_draw(270, 44, 60);
        (void)text_put(18, 194, "NITRO", T_GREY, 1);
        (void)text_put(275, 192, "km/h", T_WHITE, 1);
}

static void
hud_draw(void)
{
        char text[32];
        const int kmh = race.car[0].speed * 235 / 100 >> 8;

        (void)sprintf(text, "%d/%d", race.place, CARS);
        field_set(F_PLACE, text);
        (void)sprintf(text, "VOLTA %d/%d", race.lap < LAPS ? race.lap + 1 : LAPS, LAPS);
        field_set(F_LAP, text);
        /* tenths only: hundredths would be a blur, and redrawing them costs time */
        (void)sprintf(text, "%ld:%02ld.%ld", (long)(race.ticks / 3600), (long)(race.ticks / 60 % 60), (long)(race.ticks % 60 / 6));
        field_set(F_TIME, text);
        if (race.best_lap > 0) {
                char t[16];

                (void)sprintf(text, "VOLTA %s", clock_text(t, race.best_lap));
                field_set(F_BEST, text);
        }
        (void)sprintf(text, "%d", kmh);
        field_set(F_SPEED, text);
        field_set(F_NOTE, _state != ST_RACE ? "" : race.offroad ? "FORA DA PISTA" : race.boosting ? "NITRO!" :
            race.drifting ? "DERRAPAGEM" : race.drafting ? "VÁCUO" : "");

        /* nitro bar and the cars on the map */
        const int fill = race.boost * 74 / (race.boost_max > 0 ? race.boost_max : 1);

        gfx_rect(RGB5(2, 2, 5), 60, 196, 80, 10);
        gfx_rect(RGB5(7, 8, 13), 63, 198, 74, 6);
        if (fill > 0) {
                gfx_rect(race.boosting ? RGB5(31, 31, 28) : RGB5(8, 24, 31), 63, 198, fill, 6);
        }
        for (int i = CARS - 1; i >= 0; i--) {
                int x, y;

                map_point(race.car[i].dist >> 16, 270, 44, 60, &x, &y);
                gfx_rect(RGB5(1, 1, 3), x - 3, y - 3, 8, 8);
                gfx_rect(i == 0 ? RGB5(31, 6, 4) : race.car[i].color, x - 2, y - 2, 6, 6);
        }
}

/* ---- screens ---- */

static void
bar(int x, int y, const char *name, int value, uint16_t color)
{
        (void)text_put(x, y, name, T_WHITE, 1);
        gfx_rect(RGB5(5, 6, 10), x + 82, y + 4, 104, 8);
        gfx_rect(color, x + 83, y + 5, value, 6);
}

static void
menu_sky(void)
{
        gfx_sky(RGB5(2, 2, 8), RGB5(11, 5, 17), RGB5(3, 3, 7), 150);
}

static void
state_set(state_t s)
{
        static const char *const help_car = "\x01 \x02 carro     C confirma     B volta";
        static const char *const help_track = "\x01 \x02 pista     C corre     B volta";
        char text[48], t[16];

        _state = s;
        _time = 0;
        _down = 0;
        switch (s) {
        case ST_COPYRIGHT:
                text_clear();
                text_center(105, "© Eliel 2026", T_WHITE, 1);
                break;
        case ST_TITLE:
                text_clear();
                sound_engine(0, false);
                break;
        case ST_CAR:
                menu_sky();
                text_clear();
                (void)text_put(18, 12, "ESCOLHA O CARRO", T_FIRE, 1);
                text_center(30, g_cars[car_index].name, T_ICE, 2);
                text_center(200, help_car, T_GREY, 1);
                break;
        case ST_TRACK:
                race_track_load();
                race_reset();
                world_track_load();
                menu_sky();
                text_clear();
                (void)text_put(18, 12, "ESCOLHA A PISTA", T_FIRE, 1);
                text_center(30, g_tracks[track_index].name, T_ICE, 2);
                map_draw(82, 120, 110);
                (void)text_put(152, 72, _track_notes[track_index], T_WHITE, 1);
                (void)sprintf(text, "%d voltas, %d carros", LAPS, CARS);
                (void)text_put(152, 88, text, T_GREY, 1);
                (void)text_put(152, 112, "Melhor corrida", T_YELLOW, 1);
                (void)text_put(152, 126, save.best_race[track_index] > 0 ? clock_text(t, save.best_race[track_index]) : "-:--.--", T_WHITE, 1);
                (void)text_put(152, 146, "Melhor volta", T_YELLOW, 1);
                (void)text_put(152, 160, save.best_lap[track_index] > 0 ? clock_text(t, save.best_lap[track_index]) : "-:--.--", T_WHITE, 1);
                text_center(200, help_track, T_GREY, 1);
                break;
        case ST_COUNTDOWN:
                race_track_load();
                race_reset();
                world_track_load();
                hud_open();
                sound_music(true);
                break;
        case ST_PAUSE:
                _choice = 0;
                sound_engine(0, false);
                sound_skid(false);
                break;
        case ST_RESULT:
                _new_race = race.place == 1 && (save.best_race[track_index] == 0 || race.ticks < save.best_race[track_index]);
                _new_lap = save.best_lap[track_index] == 0 || race.best_lap < save.best_lap[track_index];
                if (_new_race) {
                        save.best_race[track_index] = race.ticks;
                }
                if (_new_lap) {
                        save.best_lap[track_index] = race.best_lap;
                }
                if (_new_race || _new_lap) {
                        save_write();
                }
                sound_skid(false);
                text_clear();
                (void)sprintf(text, "%dº LUGAR", race.place);
                text_center(34, race.place == 1 ? "VITÓRIA!" : text, T_FIRE, 3);
                text_center(86, race.place == 1 ? "Você chegou na frente dos cinco rivais." :
                    race.place <= 3 ? "No pódio! Falta pouco para vencer." : "Use o vácuo e guarde o nitro para as retas.", T_WHITE, 1);
                (void)sprintf(text, "Tempo  %s%s", clock_text(t, race.ticks), _new_race ? "   RECORDE!" : "");
                text_center(108, text, _new_race ? T_YELLOW : T_WHITE, 1);
                (void)sprintf(text, "Melhor volta  %s%s", clock_text(t, race.best_lap), _new_lap ? "   RECORDE!" : "");
                text_center(124, text, _new_lap ? T_YELLOW : T_WHITE, 1);
                text_center(196, "C corre de novo     B escolhe a pista", T_WHITE, 1);
                break;
        default:
                break;
        }
}

static void
pause_text(void)
{
        static const char *const item[3] = { "Continuar", "Recomeçar", "Sair da corrida" };

        text_erase(60, 64, 200, 100);
        text_center(66, "PAUSA", T_FIRE, 2);
        for (int i = 0; i < 3; i++) {
                char text[32];

                (void)sprintf(text, i == _choice ? "\x02 %s \x01" : "%s", item[i]);
                text_center(102 + i * 18, text, i == _choice ? T_YELLOW : T_GREY, 1);
        }
}

static void
step(void)                              /* what a key or the clock does, once per drawn frame */
{
        const uint16_t k = _down;

        _down = 0;
        switch (_state) {
        case ST_COPYRIGHT:
                if (_time > 100 || (k & OK) != 0) {
                        state_set(ST_TITLE);
                }
                break;
        case ST_TITLE:
                if ((k & OK) != 0) {
                        sound_beep(true);
                        state_set(ST_CAR);
                }
                break;
        case ST_CAR:
        case ST_TRACK: {
                int *const index = _state == ST_CAR ? &car_index : &track_index;
                const int count = _state == ST_CAR ? CAR_COUNT : TRACK_COUNT;

                if ((k & (PERIPHERAL_DIGITAL_LEFT | PERIPHERAL_DIGITAL_RIGHT)) != 0) {
                        *index = (*index + ((k & PERIPHERAL_DIGITAL_LEFT) != 0 ? count - 1 : 1)) % count;
                        sound_beep(false);
                        state_set(_state);
                } else if ((k & OK) != 0) {
                        sound_beep(true);
                        state_set(_state == ST_CAR ? ST_TRACK : ST_COUNTDOWN);
                } else if ((k & PERIPHERAL_DIGITAL_B) != 0) {
                        state_set(_state == ST_CAR ? ST_TITLE : ST_CAR);
                }
                break;
        }
        case ST_RACE:
                if (race.finished) {
                        if (_time > 0 && race.car[0].speed < 42 * 256) {
                                state_set(ST_RESULT);
                        }
                } else if ((k & PERIPHERAL_DIGITAL_START) != 0) {
                        state_set(ST_PAUSE);
                        pause_text();
                }
                break;
        case ST_PAUSE:
                if ((k & (PERIPHERAL_DIGITAL_UP | PERIPHERAL_DIGITAL_DOWN)) != 0) {
                        _choice = (_choice + ((k & PERIPHERAL_DIGITAL_UP) != 0 ? 2 : 1)) % 3;
                        sound_beep(false);
                        pause_text();
                } else if ((k & (OK | PERIPHERAL_DIGITAL_B)) != 0) {
                        if (_choice == 0 || (k & (PERIPHERAL_DIGITAL_START | PERIPHERAL_DIGITAL_B)) != 0) {
                                text_erase(60, 64, 200, 100);
                                _field[F_BIG].now[0] = '\0';
                                _state = ST_RACE;
                                _time = 60;
                        } else {
                                sound_music(false);
                                state_set(_choice == 1 ? ST_COUNTDOWN : ST_TRACK);
                        }
                }
                break;
        case ST_RESULT:
                if (_time > 40 && (k & (OK | PERIPHERAL_DIGITAL_B)) != 0) {
                        sound_engine(0, false);
                        state_set((k & OK) != 0 ? ST_COUNTDOWN : ST_TRACK);
                }
                break;
        default:
                break;
        }
}

static void
tick(void)                              /* 1/60 s */
{
        static const char *const count[4] = { "3", "2", "1", "JÁ!" };

        _time++;
        sound_tick();
        if (_state == ST_COUNTDOWN) {
                if (_time % BEAT == 1) {
                        field_set(F_BIG, count[_time / BEAT]);
                        sound_beep(_time / BEAT == 3);
                }
                sound_engine((_pad & PERIPHERAL_DIGITAL_C) != 0 ? 22 : 2, true);
                if (_time > 3 * BEAT) {
                        _state = ST_RACE;
                        _time = 0;
                }
        } else if (_state == ST_RACE || _state == ST_RESULT) {
                const bool racing = _state == ST_RACE && !race.finished;

                race_tick(racing ? _pad : 0);
                sound_engine(race.car[0].speed >> 8, true);
                sound_skid(race.drifting);
                if (_state == ST_RACE && _time == 45) {
                        field_set(F_BIG, "");
                }
                if (_state == ST_RACE && race.finished && _field[F_BIG].now[0] == '\0') {
                        field_set(F_BIG, "CHEGADA!");
                        sound_beep(true);
                }
        }
}

static void
draw(void)
{
        const car_spec_t *car = &g_cars[car_index];

        gfx_begin();
        switch (_state) {
        case ST_COPYRIGHT:
                gfx_clear(0);
                break;
        case ST_TITLE: {
                const bool on = _time % 64 < 44;
                static bool shown;

                if (_time < 4) {
                        shown = !on;
                }
                gfx_logo();
                if (on != shown) {
                        shown = on;
                        text_erase(60, 196, 200, 16);
                        if (on) {
                                text_center(197, "APERTE START", T_WHITE, 1);
                        }
                }
                break;
        }
        case ST_CAR:
                gfx_clear(0);
                world_showroom(car_index, _time * 2 / 3);
                gfx_rect(car->color, 0, 60, SCREEN_W, 2);
                for (int i = 0; i < CAR_COUNT; i++) {
                        gfx_rect(i == car_index ? RGB5(31, 28, 4) : RGB5(10, 11, 16), 136 + i * 13, 66, 9, 3);
                }
                if (_time < 4) {
                        text_erase(60, 150, 90, 48);
                }
                bar(66, 150, "Velocidade", (car->max_speed - 80) * 4, RGB5(31, 9, 5));
                bar(66, 165, "Aceleração", (car->acceleration - 70) * 2, RGB5(31, 24, 4));
                bar(66, 180, "Direção", (car->handling - 65) * 2, RGB5(8, 24, 31));
                break;
        case ST_TRACK:
                gfx_clear(0);
                gfx_rect(RGB5(31, 24, 4), 0, 60, SCREEN_W, 2);
                break;
        default:
                gfx_clear(60);
                world_draw(true);
                if (_state != ST_RESULT) {
                        hud_draw();
                }
                if (_state == ST_PAUSE || _state == ST_RESULT) {
                        const int y = _state == ST_PAUSE ? 58 : 28, h = _state == ST_PAUSE ? 102 : 116;

                        gfx_mesh(RGB5(1, 1, 4), 28, y, 291, y, 291, y + h, 28, y + h);
                        gfx_rect(RGB5(31, 24, 4), 28, y, 264, 2);
                        gfx_rect(RGB5(31, 24, 4), 28, y + h - 1, 264, 2);
                }
                break;
        }
        gfx_end();
}

int
main(void)
{
        int owed = 0;

        gfx_init();
        sound_init();
        save_init();
        race_track_load();
        world_track_load();
        gfx_sky(0x8000, 0x8000, 0x8000, SCREEN_H);
        state_set(ST_COPYRIGHT);
        _seen = _vblanks;
        while (true) {
                const uint32_t now = _vblanks;

                pad_read();
                step();
                /* as many rule steps as time went by: the race runs at the same pace at 30 or 20 pictures a second, NTSC or PAL */
                owed += (now - _seen) * 60;
                _seen = now;
                if (owed > 8 * _rate) {
                        owed = 8 * _rate;
                }
                for (; owed >= _rate; owed -= _rate) {
                        tick();
                }
                draw();
        }
}

void
user_init(void)
{
        cd_block_init();
        smpc_peripheral_init();
        if (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) {
                _rate = 50;
        }
        vdp_sync_vblank_out_set(vblank_out, NULL);
        vdp2_tvmd_display_set();
}
