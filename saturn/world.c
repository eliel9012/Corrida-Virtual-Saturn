/* The 3D scene: a chase camera on the track's curve, the road in slices drawn from far to near, scenery and cars. */
#include <stdlib.h>
#include <string.h>

#include "game.h"

#define HORIZON 88
#define FOCAL 200
#define CAM_BACK 212
#define CAM_UP 92
#define NEAR (96 * 4)                   /* view space has 2 fractional bits */
#define SLICES 46
#define OBJECT_FAR (4300 * 4)

typedef struct {
        int32_t x, y, z;                /* view space, 2 fractional bits */
} view_t;

typedef struct {
        view_t v;
        int16_t sx, sy, half, edge;
        int16_t sample;
        bool seen;
} slice_t;

typedef struct {
        uint16_t top, haze, ground, ground2, far, far2, leaf, leaf2, trunk;
        uint8_t kind;                   /* 0 coast, 1 mountains, 2 desert */
} theme_t;

static const theme_t _themes[TRACK_COUNT] = {
        { RGB5(5, 13, 29), RGB5(24, 28, 31), RGB5(11, 21, 7), RGB5(9, 18, 6), RGB5(9, 17, 16), RGB5(6, 13, 13),
          RGB5(5, 19, 6), RGB5(3, 14, 5), RGB5(16, 11, 6), 0 },
        { RGB5(8, 13, 25), RGB5(26, 27, 30), RGB5(8, 16, 8), RGB5(6, 13, 7), RGB5(14, 16, 21), RGB5(9, 11, 16),
          RGB5(3, 13, 7), RGB5(2, 9, 5), RGB5(12, 8, 5), 1 },
        { RGB5(12, 6, 18), RGB5(31, 20, 9), RGB5(23, 13, 6), RGB5(20, 11, 5), RGB5(20, 8, 5), RGB5(14, 5, 5),
          RGB5(8, 16, 6), RGB5(5, 12, 5), RGB5(17, 8, 4), 2 }
};

static int32_t _cam_x, _cam_y, _cam_z;  /* 2 fractional bits */
static int32_t _nx, _nz;                /* right vector, 14 bits */
static int _heading;
static slice_t _slice[SLICES + 1];
static const theme_t *_theme;
static int16_t _sine[256];

static int32_t
project(int32_t v, int32_t z)
{
        cpu_divu_32_32_set((uint32_t)(FOCAL << 14), (uint32_t)z);
        return (v * (int32_t)cpu_divu_quotient_get()) >> 14;
}

static uint32_t
hash(uint32_t n)
{
        n = (n + 17 * track_index) * 2654435761U;
        return n ^ n >> 15;
}

static void
curve_at(int32_t dist, int32_t *x, int32_t *y, int32_t *z, int32_t *nx, int32_t *nz)
{
        const track_point_t *p = g_tracks[track_index].points;
        const track_point_t *a = &p[dist >> 16 & SAMPLE_MASK], *b = &p[((dist >> 16) + 1) & SAMPLE_MASK];
        const int32_t f = dist & 0xFFFF;

        *x = (a->x << 2) + ((b->x - a->x) * f >> 14);
        *y = (a->y << 2) + ((b->y - a->y) * f >> 14);
        *z = (a->z << 2) + ((b->z - a->z) * f >> 14);
        *nx = (a->nx << 6) + ((b->nx - a->nx) * f >> 10);
        *nz = (a->nz << 6) + ((b->nz - a->nz) * f >> 10);
}

static void
camera_set(void)
{
        const car_t *p = &race.car[0];
        const int32_t lane = p->lane * 7 / 8 >> 8;
        const int s = p->dist >> 16;
        const int32_t f = p->dist & 0xFFFF;

        curve_at(p->dist, &_cam_x, &_cam_y, &_cam_z, &_nx, &_nz);
        _cam_x += (_nx * lane >> 12) - (_nz * CAM_BACK >> 12);
        _cam_z += (_nz * lane >> 12) + (_nx * CAM_BACK >> 12);
        _cam_y += CAM_UP * 4;
        if (race.offroad && p->speed > 12 * 256) {
                _cam_y += (race.ticks & 4) ? 10 : -4;
        }
        if (race.bump > 0) {
                _cam_y += (race.bump & 3) * 8 - 12;
        }
        _heading = race_heading(s) + (((int16_t)(race_heading(s + 1) - race_heading(s))) * f >> 16);
}

static view_t
to_view(int32_t x, int32_t y, int32_t z)
{
        const int32_t rx = x - _cam_x, rz = z - _cam_z;

        return (view_t){
                (rx * (_nx >> 2) + rz * (_nz >> 2)) >> 12, y - _cam_y, (rx * (_nz >> 2) - rz * (_nx >> 2)) >> 12
        };
}

static view_t
beside(int sample, int32_t lateral)     /* a point at the side of the road, on the ground */
{
        const track_point_t *p = &g_tracks[track_index].points[sample & SAMPLE_MASK];

        return to_view((p->x << 2) + (p->nx * lateral >> 6), p->y << 2, (p->z << 2) + (p->nz * lateral >> 6));
}

/* ---- cars ---- */

enum { M_BODY, M_DARK, M_LOW, M_ACCENT, M_GLASS, M_TYRE, M_LIGHT, M_PLATE, M_HUB };

typedef struct {
        uint8_t v[4], mat, nearer;      /* nearer: drawn later than its depth says (lights on the bodywork) */
} face_t;

/* x right, y up, z forward */
static const int8_t _model[][3] = {
        /* 0 */ { -25, 5, -52 }, { 25, 5, -52 }, { -25, 19, -52 }, { 25, 19, -52 },     /* back */
        /* 4 */ { -22, 5, 58 }, { 22, 5, 58 }, { -21, 10, 58 }, { 21, 10, 58 },         /* front */
        /* 8 */ { -25, 18, 16 }, { 25, 18, 16 }, { -25, 5, 16 }, { 25, 5, 16 },         /* windscreen base */
        /* 12 */ { -20, 19, -36 }, { 20, 19, -36 }, { -15, 30, -20 }, { 15, 30, -20 },  /* cabin back */
        /* 16 */ { -15, 30, 0 }, { 15, 30, 0 }, { -20, 18, 17 }, { 20, 18, 17 },        /* cabin front */
        /* 20 */ { -26, 29, -54 }, { 26, 29, -54 }, { -26, 30, -42 }, { 26, 30, -42 },  /* wing */
        /* 24 */ { -26, 26, -54 }, { 26, 26, -54 },
        /* 26 */ { -20, 27, -52 }, { -16, 27, -52 }, { -20, 18, -48 }, { -16, 18, -48 }, /* wing posts */
        /* 30 */ { 16, 27, -52 }, { 20, 27, -52 }, { 16, 18, -48 }, { 20, 18, -48 },
        /* 34 */ { -23, 17, -53 }, { -11, 17, -53 }, { -23, 12, -53 }, { -11, 12, -53 }, /* tail lights */
        /* 38 */ { 11, 17, -53 }, { 23, 17, -53 }, { 11, 12, -53 }, { 23, 12, -53 },
        /* 42 */ { -28, 0, -46 }, { -17, 0, -46 }, { -28, 15, -46 }, { -17, 15, -46 },  /* back tyres, from behind */
        /* 46 */ { 17, 0, -46 }, { 28, 0, -46 }, { 17, 15, -46 }, { 28, 15, -46 },
        /* 50 */ { -28, 0, -28 }, { -28, 15, -28 }, { 28, 0, -28 }, { 28, 15, -28 },
        /* 54 */ { -27, 0, 28 }, { -27, 14, 28 }, { -27, 0, 45 }, { -27, 14, 45 },      /* front tyres, from the side */
        /* 58 */ { 27, 0, 28 }, { 27, 14, 28 }, { 27, 0, 45 }, { 27, 14, 45 },
        /* 62 */ { -5, 18, 17 }, { 5, 18, 17 }, { -4, 11, 57 }, { 4, 11, 57 },          /* stripe on the bonnet */
        /* 66 */ { -7, 11, -53 }, { 7, 11, -53 }, { -7, 7, -53 }, { 7, 7, -53 },        /* number plate */
        /* 70 */ { -4, 31, -20 }, { 4, 31, -20 }, { -4, 31, 0 }, { 4, 31, 0 },          /* stripe on the roof */
        /* 74 */ { -20, 9, 59 }, { -12, 9, 59 }, { -20, 6, 59 }, { -12, 6, 59 },        /* headlights */
        /* 78 */ { 12, 9, 59 }, { 20, 9, 59 }, { 12, 6, 59 }, { 20, 6, 59 }
};

#define VERTICES (sizeof(_model) / sizeof(_model[0]))

static const face_t _faces[] = {
        { { 2, 3, 1, 0 }, M_DARK, 0 }, { { 8, 9, 3, 2 }, M_BODY, 0 }, { { 6, 7, 9, 8 }, M_BODY, 0 },
        { { 7, 6, 4, 5 }, M_DARK, 0 }, { { 8, 2, 0, 10 }, M_LOW, 0 }, { { 6, 8, 10, 4 }, M_LOW, 0 },
        { { 3, 9, 11, 1 }, M_LOW, 0 }, { { 9, 7, 5, 11 }, M_LOW, 0 },
        { { 14, 15, 13, 12 }, M_GLASS, 8 }, { { 16, 17, 15, 14 }, M_BODY, 10 }, { { 17, 16, 18, 19 }, M_GLASS, 8 },
        { { 16, 14, 12, 18 }, M_GLASS, 8 }, { { 15, 17, 19, 13 }, M_GLASS, 8 },
        { { 22, 23, 21, 20 }, M_ACCENT, 60 }, { { 20, 21, 25, 24 }, M_BODY, 60 },
        { { 26, 27, 29, 28 }, M_DARK, 30 }, { { 30, 31, 33, 32 }, M_DARK, 30 },
        { { 34, 35, 37, 36 }, M_LIGHT, 20 }, { { 38, 39, 41, 40 }, M_LIGHT, 20 },
        { { 44, 45, 43, 42 }, M_TYRE, 0 }, { { 48, 49, 47, 46 }, M_TYRE, 0 },
        { { 51, 44, 42, 50 }, M_TYRE, 20 }, { { 49, 53, 52, 47 }, M_TYRE, 20 },
        { { 57, 55, 54, 56 }, M_TYRE, 20 }, { { 59, 61, 60, 58 }, M_TYRE, 20 },
        { { 64, 65, 63, 62 }, M_ACCENT, 6 }, { { 66, 67, 69, 68 }, M_PLATE, 20 }, { { 72, 73, 71, 70 }, M_ACCENT, 14 },
        { { 75, 74, 76, 77 }, M_HUB, 20 }, { { 79, 78, 80, 81 }, M_HUB, 20 }
};

#define FACES (sizeof(_faces) / sizeof(_faces[0]))

static void
draw_car(view_t at, int32_t sin, int32_t cos, uint16_t body, uint16_t accent, bool braking)
{
        int16_t x[VERTICES], y[VERTICES];
        int32_t z[VERTICES];
        const bool small = at.z > 2300 * 4;
        const uint16_t dark = gfx_mix(body, 0, 13), low = gfx_mix(body, 0, 7);
        const uint16_t color[] = {
                [M_BODY] = body, [M_DARK] = dark, [M_LOW] = low, [M_ACCENT] = accent, [M_GLASS] = RGB5(3, 5, 9),
                [M_TYRE] = RGB5(2, 2, 3), [M_LIGHT] = braking ? RGB5(31, 9, 6) : RGB5(20, 2, 2),
                [M_PLATE] = RGB5(26, 26, 22), [M_HUB] = RGB5(31, 31, 22)
        };

        if (at.z < NEAR + 60 * 4) {
                return;
        }
        if (small) {                    /* a few pixels: three blocks are enough */
                const int32_t w = project(25 * 4, at.z), h = project(30 * 4, at.z);
                const int32_t cx = CENTER_X + project(at.x, at.z), by = HORIZON - project(at.y, at.z);

                gfx_rect(color[M_TYRE], cx - w, by - h / 3, w * 2 + 1, h / 3 + 1);
                gfx_rect(body, cx - w, by - h * 2 / 3, w * 2 + 1, h / 3 + 1);
                gfx_rect(color[M_GLASS], cx - w * 2 / 3, by - h, w * 4 / 3 + 1, h / 3 + 1);
                return;
        }

        for (unsigned i = 0; i < VERTICES; i++) {
                const int32_t mx = _model[i][0], mz = _model[i][2];

                z[i] = at.z + ((mz * cos - mx * sin) >> 12);
                x[i] = CENTER_X + project(at.x + ((mx * cos + mz * sin) >> 12), z[i]);
                y[i] = HORIZON - project(at.y + _model[i][1] * 4, z[i]);
        }

        /* shadow on the road */
        int32_t gx[4], gy[4];

        for (int i = 0; i < 4; i++) {
                const int32_t mx = i == 0 || i == 3 ? -31 : 31, mz = i < 2 ? 62 : -58;
                const int32_t vz = at.z + ((mz * cos - mx * sin) >> 12);

                gx[i] = CENTER_X + project(at.x + ((mx * cos + mz * sin) >> 12), vz);
                gy[i] = HORIZON - project(at.y, vz);
        }
        gfx_mesh(RGB5(1, 1, 2), gx[0], gy[0], gx[1], gy[1], gx[2], gy[2], gx[3], gy[3]);

        uint8_t order[FACES];
        int32_t depth[FACES];
        int count = 0;

        for (unsigned f = 0; f < FACES; f++) {
                const uint8_t *v = _faces[f].v;
                const int32_t cross = (x[v[1]] - x[v[0]]) * (y[v[2]] - y[v[0]]) - (y[v[1]] - y[v[0]]) * (x[v[2]] - x[v[0]]);

                if (cross <= 0) {
                        continue;       /* seen from behind */
                }

                const int32_t d = ((z[v[0]] + z[v[1]] + z[v[2]] + z[v[3]]) >> 2) - _faces[f].nearer * 4;
                int j = count++;

                for (; j > 0 && depth[j - 1] < d; j--) {
                        depth[j] = depth[j - 1];
                        order[j] = order[j - 1];
                }
                depth[j] = d;
                order[j] = f;
        }
        for (int i = 0; i < count; i++) {
                const face_t *f = &_faces[order[i]];

                gfx_quad(color[f->mat], x[f->v[0]], y[f->v[0]], x[f->v[1]], y[f->v[1]], x[f->v[2]], y[f->v[2]],
                    x[f->v[3]], y[f->v[3]]);
        }
}

static void
draw_racer(int i)
{
        const car_t *c = &race.car[i];
        int32_t x, y, z, nx, nz;

        curve_at(c->dist, &x, &y, &z, &nx, &nz);

        const int32_t lane = c->lane >> 6;      /* 2 fractional bits */
        const view_t at = to_view(x + (nx * lane >> 14), y, z + (nz * lane >> 14));
        int32_t sin = ((nz >> 2) * (_nx >> 2) - (nx >> 2) * (_nz >> 2)) >> 10;
        int32_t cos = ((nz >> 2) * (_nz >> 2) + (nx >> 2) * (_nx >> 2)) >> 10;

        sin += c->steer * (i == 0 && race.drifting ? 26 : 11);
        if (sin * sin < 1 << 28) {
                cos = 16384 - (sin * sin >> 15);        /* close enough for small angles */
        }
        draw_car(at, sin, cos, c->color, c->accent, i == 0 && (c->speed < 256 || race.finished));
        if (i == 0 && race.boosting) {
                const int32_t bx = CENTER_X + project(at.x, at.z - 52 * 4), by = HORIZON - project(at.y + 10 * 4, at.z - 52 * 4);
                const int len = 9 + (race.ticks & 3) * 4;

                for (int s = -1; s <= 1; s += 2) {
                        gfx_quad(RGB5(8, 20, 31), bx + s * 9 - 5, by, bx + s * 9 + 5, by, bx + s * 9 + 1, by + len, bx + s * 9 - 1, by + len);
                        gfx_quad(RGB5(31, 31, 28), bx + s * 9 - 2, by, bx + s * 9 + 2, by, bx + s * 9, by + len / 2, bx + s * 9, by + len / 2);
                }
        }
        if (i == 0 && (race.drifting || (race.offroad && c->speed > 15 * 256))) {
                const uint16_t dust = race.offroad ? gfx_mix(_theme->ground, RGB5(31, 31, 31), 10) : RGB5(26, 26, 27);

                for (int s = -1; s <= 1; s += 2) {
                        const int k = (race.ticks * 3 + s * 5) & 15;
                        const int32_t bx = CENTER_X + project(at.x + s * 24 * 4, at.z - 50 * 4), by = HORIZON - project(at.y, at.z - 50 * 4);

                        gfx_mesh(dust, bx + s * k - 6, by - 6 - k / 2, bx + s * k + 6, by - 8 - k / 2, bx + s * k + 8, by + 3, bx + s * k - 8, by + 3);
                }
        }
}

/* ---- scenery ---- */

static void
flat_shape(const view_t *at, uint16_t c, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3)
{
        cpu_divu_32_32_set((uint32_t)(FOCAL << 14), (uint32_t)at->z);

        const int32_t q = cpu_divu_quotient_get();
        const int32_t cx = CENTER_X + (at->x * q >> 14), cy = HORIZON - (at->y * q >> 14);

#define X(v) (cx + ((v) * 4 * q >> 14))
#define Y(v) (cy - ((v) * 4 * q >> 14))
        gfx_quad(c, X(x0), Y(y0), X(x1), Y(y1), X(x2), Y(y2), X(x3), Y(y3));
#undef X
#undef Y
}

static void
draw_gantry(int sample)
{
        const view_t at = beside(sample, 0);

        if (at.z < NEAR || at.z > OBJECT_FAR * 3 / 2) {
                return;
        }
        for (int s = -1; s <= 1; s += 2) {
                flat_shape(&at, RGB5(22, 22, 24), s * 214 - 7, 190, s * 214 + 7, 190, s * 214 + 7, 0, s * 214 - 7, 0);
        }
        flat_shape(&at, RGB5(26, 4, 4), -221, 196, 221, 196, 221, 150, -221, 150);
        for (int i = 0; i < 14; i++) {
                const int x = -217 + i * 31;

                flat_shape(&at, RGB5(31, 31, 31), x, i & 1 ? 173 : 190, x + 31, i & 1 ? 173 : 190, x + 31, i & 1 ? 156 : 173, x, i & 1 ? 156 : 173);
        }
}

static void
draw_object(int sample, int fade)
{
        const int curve = race_curve(sample);
        const uint32_t h = hash(sample & SAMPLE_MASK);

        if ((sample & SAMPLE_MASK) == 0) {
                draw_gantry(sample);
                return;
        }
        if (abs(curve) > 520 && (sample & 3) == 1) {    /* arrow boards on the outside of the curve */
                const int side = curve > 0 ? -1 : 1;
                const view_t at = beside(sample, side * (ROAD_HALF + 62));

                if (at.z > NEAR && at.z < OBJECT_FAR) {
                        flat_shape(&at, RGB5(12, 12, 13), -2, 16, 2, 16, 2, 0, -2, 0);
                        flat_shape(&at, RGB5(30, 26, 3), -28, 50, 28, 50, 28, 16, -28, 16);
                        flat_shape(&at, RGB5(2, 2, 4), side * 12, 46, side * 2, 46, -side * 14, 33, -side * 4, 33);
                        flat_shape(&at, RGB5(2, 2, 4), -side * 4, 33, -side * 14, 33, side * 2, 20, side * 12, 20);
                }
                return;
        }
        if (sample % 3 != 0) {
                return;
        }

        const int side = h & 1 ? 1 : -1;
        const view_t at = beside(sample, side * (ROAD_HALF + 90 + (int)(h >> 3 & 255)));
        const int size = 80 + (h >> 11 & 63);
        const uint16_t leaf = gfx_mix(_theme->leaf, _theme->haze, fade), leaf2 = gfx_mix(_theme->leaf2, _theme->haze, fade);
        const uint16_t trunk = gfx_mix(_theme->trunk, _theme->haze, fade);

        if (at.z < NEAR || at.z > OBJECT_FAR) {
                return;
        }
        if (_theme->kind == 0) {        /* palm */
                const int lean = (int)(h >> 5 & 31) - 16, t = size * 3 / 2;

                flat_shape(&at, trunk, lean - 4, t, lean + 4, t, 6, 0, -6, 0);
                flat_shape(&at, leaf2, lean, t + 4, lean - 34, t + 16, lean - 62, t - 24, lean - 26, t - 2);
                flat_shape(&at, leaf2, lean, t + 4, lean + 34, t + 16, lean + 62, t - 24, lean + 26, t - 2);
                flat_shape(&at, leaf, lean, t + 6, lean - 22, t + 36, lean - 56, t + 22, lean - 22, t + 18);
                flat_shape(&at, leaf, lean, t + 6, lean + 22, t + 36, lean + 56, t + 22, lean + 22, t + 18);
        } else if (_theme->kind == 1) { /* pine, one side in the light */
                flat_shape(&at, trunk, -5, size / 4, 5, size / 4, 5, 0, -5, 0);
                flat_shape(&at, leaf, 0, size * 7 / 4, 0, size * 7 / 4, 0, size / 4, -size / 2, size / 5);
                flat_shape(&at, leaf2, 0, size * 7 / 4, 0, size * 7 / 4, size / 2, size / 5, 0, size / 4);
        } else if (h & 2) {             /* cactus */
                flat_shape(&at, leaf, -9, size, 9, size, 9, 0, -9, 0);
                flat_shape(&at, leaf2, 9, size / 2, 34, size / 2, 34, size / 3, 9, size / 3);
                flat_shape(&at, leaf, 24, size * 4 / 5, 36, size * 4 / 5, 36, size / 3, 24, size / 3);
        } else {                        /* rock */
                flat_shape(&at, gfx_mix(_theme->far, _theme->haze, fade), -size / 2, size / 3, 0, size / 2, 8, 0, -size * 2 / 3, 0);
                flat_shape(&at, gfx_mix(_theme->far2, _theme->haze, fade), 0, size / 2, size / 2, size / 4, size * 2 / 3, 0, 8, 0);
        }
}

/* four screens of hills around the whole horizon, turning with the camera */
static void
draw_horizon(void)
{
        const int scroll = _heading * 5 >> 8;           /* 1280 pixels in a full circle */

        if (_theme->kind == 0) {                        /* the sea and the sun over it */
                const int sx = ((400 - scroll) & 1279) - 100;

                gfx_quad(RGB5(31, 31, 24), sx + 14, 34, sx + 30, 34, sx + 44, 48, sx, 48);
                gfx_quad(RGB5(31, 31, 24), sx, 48, sx + 44, 48, sx + 30, 62, sx + 14, 62);
                gfx_rect(RGB5(7, 18, 27), 0, HORIZON - 7, SCREEN_W, 9);
        }
        for (int i = 0; i < 20; i++) {
                const uint32_t h = hash(i + 900);
                const int x = ((i * 64 - scroll) & 1279) - 140;
                const int tall = _theme->kind == 0 ? 10 + (h & 15) : _theme->kind == 1 ? 26 + (h & 31) : 18 + (h & 15);
                const int peak = x + 40 + (h >> 6 & 31), y = HORIZON + 2;

                if (x > SCREEN_W || x + 130 < 0 || (_theme->kind == 0 && (h & 0x100) != 0)) {
                        continue;
                }
                if (_theme->kind == 2) {                /* table mountains */
                        gfx_quad(_theme->far, x + 18, y - tall, x + 70, y - tall, x + 80, y, x, y);
                        gfx_quad(_theme->far2, x + 70, y - tall, x + 84, y - tall, x + 104, y, x + 80, y);
                } else {
                        gfx_quad(_theme->far, peak, y - tall, peak, y - tall, peak + 14, y, x, y);
                        gfx_quad(_theme->far2, peak, y - tall, peak, y - tall, x + 128, y, peak + 14, y);
                        if (_theme->kind == 1 && tall > 40) {
                                gfx_quad(RGB5(31, 31, 31), peak, y - tall, peak, y - tall, peak + tall / 4, y - tall * 3 / 4,
                                    peak - tall / 4, y - tall * 3 / 4);
                        }
                }
        }
}

/* ---- road ---- */

static void
slice_project(slice_t *s)
{
        cpu_divu_32_32_set((uint32_t)(FOCAL << 14), (uint32_t)s->v.z);

        const int32_t q = cpu_divu_quotient_get();

        s->sx = CENTER_X + (s->v.x * q >> 14);
        s->sy = HORIZON - (s->v.y * q >> 14);
        s->half = ROAD_HALF * 4 * q >> 14;
        s->edge = (ROAD_HALF + 22) * 4 * q >> 14;
}

void
world_draw(bool cars)
{
        const int here = race.car[0].dist >> 16;
        int sample = here - 2;

        camera_set();
        for (int i = 0; i <= SLICES; i++) {
                slice_t *s = &_slice[i];
                const track_point_t *p = &g_tracks[track_index].points[sample & SAMPLE_MASK];

                s->sample = sample;
                s->v = to_view(p->x << 2, p->y << 2, p->z << 2);
                s->seen = s->v.z >= NEAR;
                if (s->seen) {
                        slice_project(s);
                }
                /* near slices are short and far ones long, always on the same samples so nothing shimmers */
                sample += i < 14 ? 1 : i < 32 ? 2 - (sample & 1) : 4 - (sample & 3);
        }
        for (int i = 0; i < SLICES; i++) {              /* cut the slice that crosses the camera */
                slice_t *a = &_slice[i], *b = &_slice[i + 1];

                if (!a->seen && b->seen) {
                        const int32_t part = ((NEAR - a->v.z) << 8) / (b->v.z - a->v.z);

                        a->v.x += (b->v.x - a->v.x) * part >> 8;
                        a->v.y += (b->v.y - a->v.y) * part >> 8;
                        a->v.z = NEAR;
                        a->seen = true;
                        slice_project(a);
                        break;
                }
        }

        /* End the road exactly at the bottom of the screen: VDP1 also spends time on pixels that nobody sees. */
        for (int i = 0; i < SLICES; i++) {
                slice_t *a = &_slice[i];
                const slice_t *b = &_slice[i + 1];

                if (!a->seen || b->sy >= SCREEN_H) {
                        a->seen = false;
                        continue;
                }

                const int over = SCREEN_H - b->sy, had = a->sy - b->sy;

                if (had > over || (had > 0 && over < had * 3)) {
                        a->sx = b->sx + (a->sx - b->sx) * over / had;
                        a->half = b->half + (a->half - b->half) * over / had;
                        a->edge = b->edge + (a->edge - b->edge) * over / had;
                }
                a->sy = SCREEN_H;       /* a climb too steep to extend: straight down */
                break;
        }

        draw_horizon();
        for (int i = SLICES - 1; i >= 0; i--) {
                const slice_t *a = &_slice[i], *b = &_slice[i + 1];
                const int step = b->sample - a->sample;
                const int fade = i < 16 ? 0 : (i - 16) * 27 / (SLICES - 16);

                if (a->seen && b->seen && a->sy > b->sy) {
                        const bool band = a->sample & 8, odd = a->sample & 2;
                        const uint16_t ground = gfx_mix(band ? _theme->ground : _theme->ground2, _theme->haze, fade * 2 / 3);
                        const uint16_t road = gfx_mix(a->sample & 4 ? RGB5(12, 12, 14) : RGB5(11, 11, 13), _theme->haze, fade * 2 / 3);
                        const uint16_t curb = step > 2 ? RGB5(26, 16, 16) : odd ? RGB5(28, 5, 4) : RGB5(30, 30, 30);

                        gfx_quad(ground, 0, b->sy, SCREEN_W - 1, b->sy, SCREEN_W - 1, a->sy, 0, a->sy);
                        if (a->edge > a->half) {
                                gfx_quad(gfx_mix(curb, _theme->haze, fade * 2 / 3), b->sx - b->edge, b->sy, b->sx + b->edge, b->sy,
                                    a->sx + a->edge, a->sy, a->sx - a->edge, a->sy);
                        }
                        gfx_quad(road, b->sx - b->half, b->sy, b->sx + b->half, b->sy, a->sx + a->half, a->sy, a->sx - a->half, a->sy);
                        if ((a->sample & SAMPLE_MASK) == 0 && step == 1) {      /* finish line */
                                for (int k = 0; k < 8; k++) {
                                        const int l = 2 * k - 8;

                                        gfx_quad(k & 1 ? RGB5(30, 30, 30) : RGB5(3, 3, 3), b->sx + b->half * l / 8, b->sy,
                                            b->sx + b->half * (l + 2) / 8, b->sy, a->sx + a->half * (l + 2) / 8, a->sy,
                                            a->sx + a->half * l / 8, a->sy);
                                }
                        } else if (step < 4 && (a->sample & 4) != 0) {          /* two dashed lines: three lanes */
                                for (int s = -1; s <= 1; s += 2) {
                                        const int an = a->sx + s * a->half / 3, bn = b->sx + s * b->half / 3;
                                        const int aw = a->half / 48 + 1, bw = b->half / 48 + 1;

                                        gfx_quad(RGB5(28, 28, 28), bn - bw, b->sy, bn + bw, b->sy, an + aw, a->sy, an - aw, a->sy);
                                }
                        }
                }
                for (int o = b->sample - 1; o >= a->sample; o--) {
                        draw_object(o, fade * 2 / 3);
                        for (int c = 1; cars && c < CARS; c++) {
                                /* one lap ahead or behind is the same place */
                                if ((((race.car[c].dist >> 16) - o) & SAMPLE_MASK) == 0 && o >= here) {
                                        draw_racer(c);
                                }
                        }
                }
        }
        if (!cars) {
                return;
        }
        draw_racer(0);
        for (int o = here - 1; o >= here - 2; o--) {
                for (int c = 1; c < CARS; c++) {
                        if ((((race.car[c].dist >> 16) - o) & SAMPLE_MASK) == 0) {
                                draw_racer(c);
                        }
                }
        }
}

void
world_track_load(void)
{
        _theme = &_themes[track_index];
        gfx_sky(_theme->top, _theme->haze, gfx_mix(_theme->ground, _theme->haze, 18), HORIZON);
        if (_sine[64] == 0) {                           /* a point turning round a circle, 14 bits */
                int32_t s = 0, c = 16384 << 8;

                for (int i = 0; i < 256; i++) {
                        _sine[i] = s >> 8;

                        const int32_t t = s + (int32_t)((int64_t)c * 1608 >> 16);

                        c -= (int32_t)((int64_t)(s + t) / 2 * 1608 >> 16);
                        s = t;
                }
        }
}

/* the chosen car turning on a stage */
void
world_showroom(int car, int angle)
{
        const car_spec_t *spec = &g_cars[car];
        const int32_t sin = _sine[angle & 255], cos = _sine[(angle + 64) & 255];
        const view_t at = { 0, -33 * 4, 190 * 4 };
        int px = 0, py = 0;

        for (int i = 0; i <= 12; i++) {                 /* round platform */
                const int32_t a = _sine[(i * 256 / 12) & 255], b = _sine[(i * 256 / 12 + 64) & 255];
                const int32_t vz = at.z + (b * 82 >> 12);
                const int x = CENTER_X + project(a * 82 >> 12, vz), y = HORIZON - project(at.y, vz);
                const int cy = HORIZON - project(at.y, at.z);

                if (i > 0) {
                        gfx_quad(i & 1 ? RGB5(7, 8, 13) : RGB5(9, 10, 16), CENTER_X, cy, px, py, x, y, x, y);
                }
                px = x;
                py = y;
        }
        draw_car(at, sin, cos, spec->color, spec->accent, false);
}
