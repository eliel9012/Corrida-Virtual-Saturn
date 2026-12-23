/* The rules. Everything advances in steps of 1/60 s, so a slow frame never slows the race down. */
#include <stdlib.h>
#include <string.h>

#include "game.h"

#define ONE 65536
#define PUSH 10400                      /* the larger, the less a curve throws the car out */
#define LANE_MAX (290 * 256)

race_t race;
int car_index, track_index;

static int16_t _curve[TRACK_SAMPLE_COUNT];
static uint16_t _heading[TRACK_SAMPLE_COUNT];

static int32_t
bound(int32_t v, int32_t lo, int32_t hi)
{
        return v < lo ? lo : v > hi ? hi : v;
}

int
race_curve(int sample)
{
        return _curve[sample & SAMPLE_MASK];
}

int
race_heading(int sample)
{
        return _heading[sample & SAMPLE_MASK];
}

/* The forward vector is (nz, -nx) and "right" is (nx, nz), both 256 long. */
void
race_track_load(void)
{
        const track_point_t *p = g_tracks[track_index].points;
        uint16_t h = 0;

        for (int i = 0; i < TRACK_SAMPLE_COUNT; i++) {
                const track_point_t *a = &p[(i - 2) & SAMPLE_MASK], *b = &p[(i + 2) & SAMPLE_MASK];
                const int32_t turn = (int32_t)b->nz * a->nx - (int32_t)b->nx * a->nz;   /* sine, 65536 = 1 */

                _curve[i] = turn * 163 / 4096;  /* over four samples; 65536 / (2 pi) / 4 = 2607 per radian */
                _heading[i] = h;
                h += _curve[i];
        }
}

void
race_reset(void)
{
        static const uint16_t colors[RIVALS] = {
                RGB5(4, 12, 29), RGB5(30, 27, 3), RGB5(29, 29, 30), RGB5(5, 22, 9), RGB5(24, 8, 25)
        };
        const car_spec_t *spec = &g_cars[car_index];

        (void)memset(&race, 0, sizeof(race));
        race.boost_max = spec->boost_capacity * 256;
        race.boost = race.boost_max / 3;
        race.place = CARS;
        race.car[0].color = spec->color;
        race.car[0].accent = spec->accent;
        race.car[0].lane = 62 * 256;
        for (int i = 0; i < RIVALS; i++) {
                car_t *c = &race.car[i + 1];

                c->dist = (i + 1) * ONE * 9 / 5;
                c->lane = c->aim = (i & 1 ? 62 : -62) * 256;
                c->color = colors[i];
                c->accent = i == 2 ? RGB5(28, 5, 4) : RGB5(30, 30, 30);
        }
}

static void
rival_tick(int i)
{
        car_t *c = &race.car[i];
        const int at = c->dist >> 16;
        const int bend = abs(race_curve(at + 4));
        const int32_t gap = race.car[0].dist - c->dist;
        int32_t target = (80 + i * 5 / 2 + track_index) * 256 - bend * 2;

        target += gap > 10 * ONE ? 5 * 256 : gap < -14 * ONE ? -7 * 256 : 0;
        for (int j = 0; j < CARS; j++) {
                const car_t *o = &race.car[j];
                const int32_t ahead = o->dist - c->dist;

                if (j != i && ahead > 0 && ahead < 4 * ONE && abs(o->lane - c->lane) < 58 * 256 && o->speed < c->speed + 512) {
                        c->aim = o->lane > 0 ? o->lane - 76 * 256 : o->lane + 76 * 256;
                        if (ahead < 3 * ONE / 2) {
                                target = o->speed - 512;
                        }
                }
        }
        c->speed += c->speed < target ? 118 - (c->speed >> 8) + (i & 1) * 6 : -70;
        c->speed = bound(c->speed, 0, 120 * 256);

        const int32_t before = c->lane;

        c->lane += bound(c->aim - c->lane, -300, 300);
        c->steer += (bound((c->lane - before) * 2 / 3 + race_curve(at) / 8, -200, 200) - c->steer) / 8;
        c->dist += (c->speed * 33) >> 6;
}

static void
contact(void)
{
        car_t *p = &race.car[0];

        race.drafting = false;
        for (int i = 1; i < CARS; i++) {
                car_t *c = &race.car[i];
                const int32_t gap = c->dist - p->dist, side = c->lane - p->lane;

                if (gap > ONE && gap < 7 * ONE && abs(side) < 40 * 256 && p->speed > 40 * 256) {
                        race.drafting = true;
                }
                if (abs(gap) < ONE * 5 / 4 && abs(side) < 52 * 256) {
                        const int32_t away = side > 0 ? -1 : 1;

                        if (race.bump == 0) {
                                race.bump = 18;
                        }
                        if (abs(gap) > ONE * 3 / 4) {   /* nose to tail: the one behind loses speed */
                                if (gap > 0 && p->speed > c->speed) {
                                        p->speed = c->speed * 7 / 8;
                                        c->speed += 5 * 256;
                                } else if (gap < 0 && c->speed > p->speed) {
                                        c->speed = p->speed * 7 / 8;
                                        p->speed += 3 * 256;
                                }
                        }
                        p->lane += away * 400;
                        c->lane -= away * 300;
                        c->aim = bound(c->lane - away * 30 * 256, -120 * 256, 120 * 256);
                }
        }
}

void
race_tick(uint16_t pad)
{
        const car_spec_t *spec = &g_cars[car_index];
        car_t *p = &race.car[0];
        const int32_t v = p->speed >> 8;
        int32_t top = (94 * 256 + spec->max_speed * 256) / 2;
        int wheel = 0;

        if (race.finished) {
                pad = v > 40 ? PERIPHERAL_DIGITAL_B : 0;        /* the car slows down by itself and keeps to the road */
                wheel = bound(race_curve(p->dist >> 16) / 4 - p->lane / 256, -256, 256);
        } else {
                wheel = (pad & PERIPHERAL_DIGITAL_RIGHT ? 256 : 0) - (pad & PERIPHERAL_DIGITAL_LEFT ? 256 : 0);
        }
        p->steer += (wheel - p->steer) / 7;
        race.drifting = (pad & PERIPHERAL_DIGITAL_A) && v > 40 && wheel != 0 && !race.offroad;
        race.boosting = (pad & PERIPHERAL_DIGITAL_X) && (pad & PERIPHERAL_DIGITAL_C) && race.boost > 0 && !race.offroad;

        if (race.boosting) {
                top += 22 * 256;
        } else if (race.drafting) {
                top += 7 * 256;
        }
        if (pad & PERIPHERAL_DIGITAL_C) {
                int32_t push = spec->acceleration * (top * 5 / 4 - p->speed) / top;

                push += race.boosting ? 90 : race.drafting ? 24 : 0;
                p->speed += p->speed < top ? (push > 6 ? push : 6) : -40;
        } else {
                p->speed -= 30;
        }
        if (pad & PERIPHERAL_DIGITAL_B) {
                p->speed -= 300;
        }
        if (race.drifting) {
                p->speed -= 3000 / spec->drift_grip;
        }
        race.boost += race.boosting ? -170 : race.drifting ? 130 : race.drafting ? 60 : 14;
        race.boost = bound(race.boost, 0, race.boost_max);

        /* steering against the push of the curve */
        const int32_t grip = (v < 45 ? v : 45) * spec->handling / 45 * 690 / 100 * (race.drifting ? 13 : 8) / 8;

        const int32_t push_out = race_curve(p->dist >> 16) * (v * v / 8) / (PUSH / 8);
        const int32_t strain = abs(push_out) - grip / 3;

        p->lane += p->steer * grip / 256;
        p->lane -= push_out;
        if (strain > 0) {               /* a tight curve taken fast costs speed; less so in a drift */
                p->speed -= race.drifting ? strain / 14 : strain / 5;
        }
        p->lane = bound(p->lane, -LANE_MAX, LANE_MAX);
        race.offroad = abs(p->lane) > (ROAD_HALF + 14) * 256;
        if (race.offroad && p->speed > 45 * 256) {
                p->speed -= 260;
        }
        if ((pad & PERIPHERAL_DIGITAL_Y) && v < 30) {
                p->lane -= p->lane / 16;        /* tow back to the road */
        }
        p->speed = bound(p->speed, 0, 130 * 256);
        p->dist += (p->speed * 33) >> 6;

        for (int i = 1; i < CARS; i++) {
                rival_tick(i);
        }
        contact();
        if (race.bump > 0) {
                race.bump--;
        }
        if (race.finished) {
                return;
        }

        race.place = 1;
        for (int i = 1; i < CARS; i++) {
                race.place += race.car[i].dist > p->dist;
        }
        race.ticks++;
        race.lap_ticks++;
        if (p->dist >> 16 >= (race.lap + 1) * TRACK_SAMPLE_COUNT) {
                race.lap++;
                if (race.best_lap == 0 || race.lap_ticks < race.best_lap) {
                        race.best_lap = race.lap_ticks;
                }
                race.lap_ticks = 0;
                race.finished = race.lap >= LAPS;
        }
}
