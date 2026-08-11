#include <yaul.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "generated/tracks.h"
#include "generated/audio.h"

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 224
#define SCREEN_CENTER_X 160
#define HORIZON_Y 77
#define FOCAL_LENGTH 150
#define LOGO_TEXTURE_SIZE (SCREEN_WIDTH * SCREEN_HEIGHT * 2)

#define MAX_COMMANDS 420
#define VISIBLE_SEGMENTS 62
#define SEGMENT_STEP 2
#define ROAD_HALF_16 168
#define CURB_EXTRA_16 28
#define CAMERA_BACK_16 64
#define CAMERA_HEIGHT_16 38

#define LAPS_TO_WIN 3
#define RIVAL_COUNT 5
#define Q8_ONE 256
#define Q16_ONE 65536
#define TRACK_Q16 (TRACK_SAMPLE_COUNT * Q16_ONE)

#define COLOR_WHITE 0xFFFF
#define COLOR_BLACK 0x8000
#define COLOR_RED 0x801D
#define COLOR_YELLOW 0x83FF
#define COLOR_ROAD_A 0xBDEF
#define COLOR_ROAD_B 0xB18C
#define COLOR_DARK_ROAD 0x94A5
#define COLOR_GLASS 0xD104
#define COLOR_SHADOW 0x8421
#define COLOR_TITLE_BG 0x8C20
#define COLOR_TITLE_PANEL 0x8842
#define COLOR_TITLE_RED 0x801F
#define COLOR_TITLE_ORANGE 0x81BF
#define COLOR_TITLE_BLUE 0xFC00

typedef enum {
    GAME_COPYRIGHT,
    GAME_LOGO,
    GAME_TITLE,
    GAME_SELECT,
    GAME_COUNTDOWN,
    GAME_RACING,
    GAME_PAUSED,
    GAME_FINISHED
} game_state_t;

typedef struct {
    int16_t x;
    int16_t y;
    int16_t road_half;
    int16_t shoulder_half;
    int32_t depth;
    bool visible;
} projected_road_t;

typedef struct {
    int32_t progress_q16;
    int32_t speed_q8;
    int16_t lane_q8;
    int16_t target_speed;
    int16_t color;
} rival_t;

typedef struct {
    int16_t screen_x;
    int16_t screen_y;
    int16_t width;
    int16_t rival_index;
    int32_t depth;
} projected_rival_t;

typedef struct {
    int32_t progress_q16;
    int32_t speed_q8;
    int16_t lane_q8;
    int16_t boost_q8;
    int16_t boost_capacity_q8;
    int16_t lap;
    int32_t race_frames;
    int32_t best_lap_frames;
    int32_t current_lap_frames;
    int16_t place;
    bool drifting;
    bool boosting;
    bool drafting;
    bool offroad;
} player_t;

static smpc_peripheral_digital_t _digital;
static vdp1_cmdt_list_t *_cmdt_list;
static vdp1_vram_t _logo_tex_base;
static uint16_t _cmd_count;
static projected_road_t _projected[VISIBLE_SEGMENTS + 1];

static game_state_t _state = GAME_COPYRIGHT;
static game_state_t _state_before_pause = GAME_RACING;
static player_t _player;
static rival_t _rivals[RIVAL_COUNT];
static int16_t _selected_car;
static int16_t _selected_track;
static int16_t _selection_row;
static int16_t _countdown_frames;
static int16_t _frames_per_second = 60;
static int16_t _frame_scale_q8 = Q8_ONE;
static uint32_t _frame_counter;
static int32_t _audio_loop_frames;
static int16_t _splash_frames;

extern uint8_t asset_logo_tex[];
extern uint8_t asset_logo_tex_end[];

static const uint16_t _rival_colors[RIVAL_COUNT] = {
    0xE5C5, 0x83FF, 0xFFFF, 0xD129, 0x91D2
};

static const int16_t _rival_lanes[RIVAL_COUNT] = {
    -620, 610, -300, 320, 0
};

static int32_t clamp_i32(int32_t value, int32_t minimum, int32_t maximum);
static int16_t clamp_screen(int32_t value);
static int32_t wrap_progress(int32_t progress_q16);
static int32_t scale_per_frame(int32_t value);
static int32_t race_audio_loop_frames(void);
static uint16_t shade_color(uint16_t color, int16_t numerator, int16_t denominator);
static rgb1555_t color_value(uint16_t raw);
static const track_t *current_track(void);
static const car_spec_t *current_car(void);
static void reset_race(void);
static void start_race_audio(void);
static void update_input(void);
static void update_splash(void);
static void update_title(void);
static void update_selection(void);
static void update_countdown(void);
static void update_race(void);
static void update_rivals(void);
static void update_place(void);
static void handle_collisions_and_draft(void);
static void render_frame(void);
static void render_world(void);
static void render_title_scene(void);
static void draw_countdown_digit(int16_t number);
static void render_player_car(void);
static void render_rivals(void);
static void render_text(void);
static void begin_commands(void);
static void end_commands(void);
static void add_polygon(uint16_t color, int16_t ax, int16_t ay, int16_t bx, int16_t by,
    int16_t cx, int16_t cy, int16_t dx, int16_t dy);
static void add_mesh_polygon(uint16_t color, int16_t ax, int16_t ay, int16_t bx, int16_t by,
    int16_t cx, int16_t cy, int16_t dx, int16_t dy);
static void add_logo_sprite(void);
static bool project_world_point(int32_t world_x, int32_t world_y, int32_t world_z,
    int16_t *screen_x, int16_t *screen_y, int32_t *depth);
static void project_road(void);
static void draw_low_poly_car(int16_t x, int16_t base_y, int16_t width,
    uint16_t body, uint16_t accent, bool player_car);
static void _vblank_out_handler(void *work);

static int32_t
clamp_i32(int32_t value, int32_t minimum, int32_t maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static int16_t
clamp_screen(int32_t value)
{
    return (int16_t)clamp_i32(value, -512, 511);
}

static int32_t
wrap_progress(int32_t progress_q16)
{
    int32_t wrapped = progress_q16 % TRACK_Q16;
    if (wrapped < 0) {
        wrapped += TRACK_Q16;
    }
    return wrapped;
}

static int32_t
scale_per_frame(int32_t value)
{
    return (value * _frame_scale_q8) >> 8;
}

static int32_t
race_audio_loop_frames(void)
{
    return (RACE_AUDIO_SECTORS * _frames_per_second) / 75;
}

static uint16_t
shade_color(uint16_t color, int16_t numerator, int16_t denominator)
{
    int16_t r = color & 31;
    int16_t g = (color >> 5) & 31;
    int16_t b = (color >> 10) & 31;

    r = (int16_t)clamp_i32((r * numerator) / denominator, 0, 31);
    g = (int16_t)clamp_i32((g * numerator) / denominator, 0, 31);
    b = (int16_t)clamp_i32((b * numerator) / denominator, 0, 31);
    return (uint16_t)(0x8000 | (b << 10) | (g << 5) | r);
}

static rgb1555_t
color_value(uint16_t raw)
{
    rgb1555_t color;
    color.raw = raw;
    return color;
}

static const track_t *
current_track(void)
{
    return &g_tracks[_selected_track];
}

static const car_spec_t *
current_car(void)
{
    return &g_cars[_selected_car];
}

static void
reset_race(void)
{
    const car_spec_t *car = current_car();

    (void)memset(&_player, 0, sizeof(_player));
    _player.boost_capacity_q8 = car->boost_capacity * Q8_ONE;
    _player.boost_q8 = _player.boost_capacity_q8;
    _player.place = 1;

    for (int16_t i = 0; i < RIVAL_COUNT; i++) {
        _rivals[i].progress_q16 = -((i + 1) * Q16_ONE * 3) / 5;
        _rivals[i].speed_q8 = (70 + i * 3) * Q8_ONE;
        _rivals[i].target_speed = (int16_t)(85 + ((i * 7) % 13));
        _rivals[i].lane_q8 = _rival_lanes[i];
        _rivals[i].color = (int16_t)_rival_colors[i];
    }

    /* Three short 0.4 second beats: 1.2 seconds in both NTSC and PAL. */
    _countdown_frames = ((2 * _frames_per_second) / 5) * 3;
    _audio_loop_frames = 0;
    start_race_audio();
    _state = GAME_COUNTDOWN;
}

static void
start_race_audio(void)
{
    if (RACE_AUDIO_START_FAD > 0 && RACE_AUDIO_SECTORS > 0) {
        (void)cd_block_cmd_disk_play(0, RACE_AUDIO_START_FAD, RACE_AUDIO_SECTORS);
    }
    _audio_loop_frames = 0;
}

static void
update_input(void)
{
    smpc_peripheral_process();
    smpc_peripheral_digital_port(1, &_digital);

    switch (_state) {
    case GAME_COPYRIGHT:
    case GAME_LOGO:
        update_splash();
        break;
    case GAME_TITLE:
        update_title();
        break;
    case GAME_SELECT:
        update_selection();
        break;
    case GAME_COUNTDOWN:
        update_countdown();
        break;
    case GAME_RACING:
        if ((_digital.held.raw & PERIPHERAL_DIGITAL_START) != 0) {
            _state_before_pause = _state;
            _state = GAME_PAUSED;
        } else {
            update_race();
        }
        break;
    case GAME_PAUSED:
        if ((_digital.held.raw & PERIPHERAL_DIGITAL_START) != 0) {
            _state = _state_before_pause;
        }
        break;
    case GAME_FINISHED:
        if ((_digital.held.raw & (PERIPHERAL_DIGITAL_START | PERIPHERAL_DIGITAL_C)) != 0) {
            reset_race();
        } else if ((_digital.held.raw & PERIPHERAL_DIGITAL_X) != 0) {
            _state = GAME_SELECT;
            _selection_row = 0;
        }
        break;
    }
}

static void
update_splash(void)
{
    const bool skipped =
        (_digital.held.raw & (PERIPHERAL_DIGITAL_START | PERIPHERAL_DIGITAL_C)) != 0;

    _splash_frames++;
    if (!skipped && ((_state == GAME_COPYRIGHT &&
            _splash_frames < (_frames_per_second * 5) / 2) ||
            (_state == GAME_LOGO && _splash_frames < _frames_per_second * 3))) {
        return;
    }

    _splash_frames = 0;
    _state = (_state == GAME_COPYRIGHT) ? GAME_LOGO : GAME_TITLE;
}

static void
update_title(void)
{
    if ((_digital.held.raw & (PERIPHERAL_DIGITAL_START | PERIPHERAL_DIGITAL_C)) != 0) {
        _state = GAME_SELECT;
        _selection_row = 0;
    }
}

static void
update_selection(void)
{
    const uint16_t edge = _digital.held.raw;

    if ((edge & PERIPHERAL_DIGITAL_UP) != 0) {
        _selection_row--;
        if (_selection_row < 0) {
            _selection_row = 2;
        }
    }
    if ((edge & PERIPHERAL_DIGITAL_DOWN) != 0) {
        _selection_row++;
        if (_selection_row > 2) {
            _selection_row = 0;
        }
    }
    if ((edge & PERIPHERAL_DIGITAL_LEFT) != 0) {
        if (_selection_row == 0) {
            _selected_car = (_selected_car + CAR_COUNT - 1) % CAR_COUNT;
        } else if (_selection_row == 1) {
            _selected_track = (_selected_track + TRACK_COUNT - 1) % TRACK_COUNT;
        }
    }
    if ((edge & PERIPHERAL_DIGITAL_RIGHT) != 0) {
        if (_selection_row == 0) {
            _selected_car = (_selected_car + 1) % CAR_COUNT;
        } else if (_selection_row == 1) {
            _selected_track = (_selected_track + 1) % TRACK_COUNT;
        }
    }
    if ((edge & (PERIPHERAL_DIGITAL_C | PERIPHERAL_DIGITAL_START)) != 0) {
        if (_selection_row < 2) {
            _selection_row++;
        } else {
            reset_race();
        }
    }
    if ((edge & PERIPHERAL_DIGITAL_B) != 0) {
        _state = GAME_TITLE;
    }
}

static void
update_countdown(void)
{
    if ((_digital.held.raw & PERIPHERAL_DIGITAL_B) != 0) {
        _state = GAME_SELECT;
        return;
    }

    _countdown_frames--;
    _audio_loop_frames++;
    if (_audio_loop_frames >= race_audio_loop_frames()) {
        start_race_audio();
    }
    if (_countdown_frames <= 0) {
        _state = GAME_RACING;
    }
}

static void
update_race(void)
{
    const car_spec_t *car = current_car();
    const uint16_t pressed = _digital.pressed.raw;
    const int32_t old_wrapped = wrap_progress(_player.progress_q16);
    int32_t max_speed = car->max_speed * Q8_ONE;
    int16_t steer = 0;

    if ((pressed & PERIPHERAL_DIGITAL_LEFT) != 0) {
        steer--;
    }
    if ((pressed & PERIPHERAL_DIGITAL_RIGHT) != 0) {
        steer++;
    }

    _player.drifting = (pressed & PERIPHERAL_DIGITAL_A) != 0 &&
        _player.speed_q8 > 35 * Q8_ONE && steer != 0;
    _player.boosting = (pressed & PERIPHERAL_DIGITAL_X) != 0 &&
        (pressed & PERIPHERAL_DIGITAL_C) != 0 && _player.boost_q8 > 0;

    if ((pressed & PERIPHERAL_DIGITAL_C) != 0) {
        int32_t acceleration = car->acceleration;
        if (_player.drafting) {
            acceleration += 24;
        }
        _player.speed_q8 += scale_per_frame(acceleration);
    } else {
        _player.speed_q8 -= scale_per_frame(14);
    }

    if ((pressed & PERIPHERAL_DIGITAL_B) != 0) {
        _player.speed_q8 -= scale_per_frame(310);
    }

    if (_player.boosting) {
        max_speed += 14 * Q8_ONE;
        _player.speed_q8 += scale_per_frame(92);
        _player.boost_q8 -= scale_per_frame(5 * Q8_ONE / 4);
    } else if (_player.drifting || _player.drafting) {
        _player.boost_q8 += scale_per_frame(_player.drifting ? 48 : 30);
    } else {
        _player.boost_q8 += scale_per_frame(10);
    }

    _player.boost_q8 = clamp_i32(_player.boost_q8, 0, _player.boost_capacity_q8);

    if (steer != 0 && _player.speed_q8 > 3 * Q8_ONE) {
        int32_t steer_step = (18 * car->handling) / 100;
        if (_player.drifting) {
            steer_step = (steer_step * 15) / 10;
        }
        _player.lane_q8 += (int16_t)(steer * scale_per_frame(steer_step));
    }

    _player.lane_q8 = (int16_t)clamp_i32(_player.lane_q8, -1900, 1900);
    _player.offroad = abs(_player.lane_q8) > 1180;
    if (_player.offroad) {
        _player.speed_q8 -= scale_per_frame(125);
        max_speed = 54 * Q8_ONE;
    }

    if ((pressed & PERIPHERAL_DIGITAL_Y) != 0) {
        _player.lane_q8 = 0;
        if (_player.speed_q8 > 35 * Q8_ONE) {
            _player.speed_q8 = 35 * Q8_ONE;
        }
    }

    _player.speed_q8 = clamp_i32(_player.speed_q8, 0, max_speed);
    _player.progress_q16 += scale_per_frame((_player.speed_q8 * 25) >> 6);

    if (wrap_progress(_player.progress_q16) < old_wrapped) {
        if (_player.current_lap_frames > 0 &&
            (_player.best_lap_frames == 0 || _player.current_lap_frames < _player.best_lap_frames)) {
            _player.best_lap_frames = _player.current_lap_frames;
        }
        _player.current_lap_frames = 0;
        _player.lap++;
        if (_player.lap >= LAPS_TO_WIN) {
            _state = GAME_FINISHED;
        }
    }

    _player.race_frames++;
    _player.current_lap_frames++;
    _audio_loop_frames++;
    if (_audio_loop_frames >= race_audio_loop_frames()) {
        start_race_audio();
    }
    update_rivals();
    handle_collisions_and_draft();
    update_place();
}

static void
update_rivals(void)
{
    for (int16_t i = 0; i < RIVAL_COUNT; i++) {
        rival_t *rival = &_rivals[i];
        const int32_t gap = _player.progress_q16 - rival->progress_q16;
        int16_t target = rival->target_speed;

        if (gap > 6 * Q16_ONE) {
            target += 6;
        } else if (gap < -7 * Q16_ONE) {
            target -= 5;
        }

        if (rival->speed_q8 < target * Q8_ONE) {
            rival->speed_q8 += scale_per_frame(34 + i * 2);
        } else {
            rival->speed_q8 -= scale_per_frame(28);
        }

        rival->progress_q16 += scale_per_frame((rival->speed_q8 * 25) >> 6);
    }
}

static void
handle_collisions_and_draft(void)
{
    _player.drafting = false;

    for (int16_t i = 0; i < RIVAL_COUNT; i++) {
        const int32_t gap = _rivals[i].progress_q16 - _player.progress_q16;
        const int32_t lane_gap = abs(_rivals[i].lane_q8 - _player.lane_q8);

        if (gap > Q16_ONE / 3 && gap < 5 * Q16_ONE && lane_gap < 380) {
            _player.drafting = true;
        }

        if (abs(gap) < Q16_ONE / 3 && lane_gap < 360) {
            _player.speed_q8 = (_player.speed_q8 * 7) / 10;
            _player.lane_q8 += (_player.lane_q8 <= _rivals[i].lane_q8) ? -120 : 120;
        }
    }
}

static void
update_place(void)
{
    int16_t place = 1;
    for (int16_t i = 0; i < RIVAL_COUNT; i++) {
        if (_rivals[i].progress_q16 > _player.progress_q16) {
            place++;
        }
    }
    _player.place = place;
}

static void
begin_commands(void)
{
    static const int16_vec2_t system_clip =
        INT16_VEC2_INITIALIZER(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1);
    static const int16_vec2_t local_origin = INT16_VEC2_INITIALIZER(0, 0);

    _cmd_count = 0;

    vdp1_cmdt_t *clip = &_cmdt_list->cmdts[_cmd_count++];
    vdp1_cmdt_system_clip_coord_set(clip);
    vdp1_cmdt_vtx_system_clip_coord_set(clip, system_clip);

    vdp1_cmdt_t *local = &_cmdt_list->cmdts[_cmd_count++];
    vdp1_cmdt_local_coord_set(local);
    vdp1_cmdt_vtx_local_coord_set(local, local_origin);
}

static void
end_commands(void)
{
    if (_cmd_count >= MAX_COMMANDS) {
        _cmd_count = MAX_COMMANDS - 1;
    }
    vdp1_cmdt_end_set(&_cmdt_list->cmdts[_cmd_count++]);
    _cmdt_list->count = _cmd_count;
}

static void
add_polygon(uint16_t color, int16_t ax, int16_t ay, int16_t bx, int16_t by,
    int16_t cx, int16_t cy, int16_t dx, int16_t dy)
{
    if (_cmd_count >= MAX_COMMANDS - 1) {
        return;
    }

    vdp1_cmdt_t *cmdt = &_cmdt_list->cmdts[_cmd_count++];
    const int16_vec2_t points[4] = {
        INT16_VEC2_INITIALIZER(ax, ay),
        INT16_VEC2_INITIALIZER(bx, by),
        INT16_VEC2_INITIALIZER(cx, cy),
        INT16_VEC2_INITIALIZER(dx, dy)
    };
    const vdp1_cmdt_draw_mode_t draw_mode = { .raw = 0x0000 };

    vdp1_cmdt_polygon_set(cmdt);
    vdp1_cmdt_color_set(cmdt, color_value(color));
    vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
    vdp1_cmdt_vtx_set(cmdt, points);
}

static void
add_mesh_polygon(uint16_t color, int16_t ax, int16_t ay, int16_t bx, int16_t by,
    int16_t cx, int16_t cy, int16_t dx, int16_t dy)
{
    if (_cmd_count >= MAX_COMMANDS - 1) {
        return;
    }

    vdp1_cmdt_t *cmdt = &_cmdt_list->cmdts[_cmd_count++];
    const int16_vec2_t points[4] = {
        INT16_VEC2_INITIALIZER(ax, ay),
        INT16_VEC2_INITIALIZER(bx, by),
        INT16_VEC2_INITIALIZER(cx, cy),
        INT16_VEC2_INITIALIZER(dx, dy)
    };
    const vdp1_cmdt_draw_mode_t draw_mode = { .mesh_enable = true };

    vdp1_cmdt_polygon_set(cmdt);
    vdp1_cmdt_color_set(cmdt, color_value(color));
    vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
    vdp1_cmdt_vtx_set(cmdt, points);
}

static void
add_logo_sprite(void)
{
    if (_cmd_count >= MAX_COMMANDS - 1) {
        return;
    }

    vdp1_cmdt_t *cmdt = &_cmdt_list->cmdts[_cmd_count++];
    const vdp1_cmdt_draw_mode_t draw_mode = {
        .color_mode = VDP1_CMDT_CM_RGB_32768,
        .trans_pixel_disable = true,
        .pre_clipping_disable = true
    };

    vdp1_cmdt_normal_sprite_set(cmdt);
    vdp1_cmdt_draw_mode_set(cmdt, draw_mode);
    vdp1_cmdt_char_size_set(cmdt, SCREEN_WIDTH, SCREEN_HEIGHT);
    vdp1_cmdt_char_base_set(cmdt, _logo_tex_base);
    cmdt->cmd_xa = 0;
    cmdt->cmd_ya = 0;
}

static bool
project_world_point(int32_t world_x, int32_t world_y, int32_t world_z,
    int16_t *screen_x, int16_t *screen_y, int32_t *depth)
{
    const track_t *track = current_track();
    const int32_t wrapped = wrap_progress(_player.progress_q16);
    const int16_t index = (int16_t)(wrapped >> 16);
    const int16_t next_index = (index + 1) & (TRACK_SAMPLE_COUNT - 1);
    const int32_t fraction = wrapped & 0xFFFF;
    const track_point_t *origin = &track->points[index];
    const track_point_t *next = &track->points[next_index];
    const int32_t origin_x = origin->x + (((int32_t)next->x - origin->x) * fraction >> 16);
    const int32_t origin_y = origin->y + (((int32_t)next->y - origin->y) * fraction >> 16);
    const int32_t origin_z = origin->z + (((int32_t)next->z - origin->z) * fraction >> 16);
    const int32_t normal_x = origin->nx + (((int32_t)next->nx - origin->nx) * fraction >> 16);
    const int32_t normal_z = origin->nz + (((int32_t)next->nz - origin->nz) * fraction >> 16);
    const int32_t tx = normal_z;
    const int32_t tz = -normal_x;
    const int32_t lane_world_16 = _player.lane_q8 / 16;
    const int32_t camera_x = origin_x - (tx * CAMERA_BACK_16) / TRACK_NORMAL_SCALE +
        (normal_x * lane_world_16) / TRACK_NORMAL_SCALE;
    const int32_t camera_y = origin_y + CAMERA_HEIGHT_16;
    const int32_t camera_z = origin_z - (tz * CAMERA_BACK_16) / TRACK_NORMAL_SCALE +
        (normal_z * lane_world_16) / TRACK_NORMAL_SCALE;
    const int32_t relative_x = world_x - camera_x;
    const int32_t relative_y = world_y - camera_y;
    const int32_t relative_z = world_z - camera_z;
    const int32_t view_x = (relative_x * normal_x + relative_z * normal_z) /
        TRACK_NORMAL_SCALE;
    const int32_t view_z = (relative_x * tx + relative_z * tz) / TRACK_NORMAL_SCALE;

    if (view_z < 24) {
        return false;
    }

    *screen_x = clamp_screen(SCREEN_CENTER_X + (view_x * FOCAL_LENGTH) / view_z);
    *screen_y = clamp_screen(HORIZON_Y - (relative_y * FOCAL_LENGTH) / view_z);
    *depth = view_z;
    return true;
}

static void
project_road(void)
{
    const track_t *track = current_track();
    const int32_t wrapped = wrap_progress(_player.progress_q16);
    const int16_t base_index = (int16_t)(wrapped >> 16);

    for (int16_t i = 0; i <= VISIBLE_SEGMENTS; i++) {
        const int16_t index = (base_index + 2 + i * SEGMENT_STEP) & (TRACK_SAMPLE_COUNT - 1);
        const track_point_t *point = &track->points[index];
        int16_t center_x;
        int16_t center_y;
        int32_t depth;

        _projected[i].visible = project_world_point(point->x, point->y, point->z,
            &center_x, &center_y, &depth);
        _projected[i].x = center_x;
        _projected[i].y = center_y;
        _projected[i].depth = depth;

        if (_projected[i].visible) {
            int32_t road_half = (ROAD_HALF_16 * FOCAL_LENGTH) / depth;
            int32_t shoulder_half = ((ROAD_HALF_16 + CURB_EXTRA_16) * FOCAL_LENGTH) / depth;
            _projected[i].road_half = (int16_t)clamp_i32(road_half, 1, 260);
            _projected[i].shoulder_half = (int16_t)clamp_i32(shoulder_half, 2, 300);
        }
    }
}

static void
render_world(void)
{
    const track_t *track = current_track();

    add_polygon(track->sky, 0, 0, SCREEN_WIDTH - 1, 0,
        SCREEN_WIDTH - 1, HORIZON_Y + 8, 0, HORIZON_Y + 8);
    add_polygon(track->terrain, 0, HORIZON_Y - 1, SCREEN_WIDTH - 1, HORIZON_Y - 1,
        SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, 0, SCREEN_HEIGHT - 1);

    for (int16_t i = 0; i < 8; i++) {
        int16_t left = (int16_t)(i * 48 - 40);
        int16_t peak = (int16_t)(HORIZON_Y - 20 - ((i * 13 + _selected_track * 9) % 32));
        add_polygon(i & 1 ? track->mountain : shade_color(track->mountain, 4, 5),
            left, HORIZON_Y + 5, left + 28, peak, left + 62, HORIZON_Y + 5,
            left + 62, HORIZON_Y + 5);
    }

    project_road();

    for (int16_t i = VISIBLE_SEGMENTS - 1; i >= 0; i--) {
        const projected_road_t *near = &_projected[i];
        const projected_road_t *far = &_projected[i + 1];
        if (!near->visible || !far->visible || near->y < far->y - 20) {
            continue;
        }

        const uint16_t curb = ((i + (_player.progress_q16 >> 17)) & 2) ? COLOR_RED : COLOR_WHITE;
        const uint16_t road = (i & 1) ? COLOR_ROAD_A : COLOR_ROAD_B;

        add_polygon(curb,
            clamp_screen(near->x - near->shoulder_half), near->y,
            clamp_screen(near->x + near->shoulder_half), near->y,
            clamp_screen(far->x + far->shoulder_half), far->y,
            clamp_screen(far->x - far->shoulder_half), far->y);

        add_polygon(road,
            clamp_screen(near->x - near->road_half), near->y,
            clamp_screen(near->x + near->road_half), near->y,
            clamp_screen(far->x + far->road_half), far->y,
            clamp_screen(far->x - far->road_half), far->y);

        if ((i & 3) == 0 && near->road_half > 5) {
            const int16_t near_line = (int16_t)clamp_i32(near->road_half / 22, 1, 4);
            const int16_t far_line = (int16_t)clamp_i32(far->road_half / 22, 1, 3);
            add_polygon(COLOR_WHITE,
                near->x - near_line, near->y,
                near->x + near_line, near->y,
                far->x + far_line, far->y,
                far->x - far_line, far->y);
        }
    }
}

static void
draw_low_poly_car(int16_t x, int16_t base_y, int16_t width,
    uint16_t body, uint16_t accent, bool player_car)
{
    const int16_t half = width / 2;
    const int16_t height = (width * 11) / 16;
    const int16_t roof_half = (width * 5) / 16;
    const int16_t wheel = (int16_t)clamp_i32(width / 7, 1, 6);
    const int16_t spoiler_y = base_y - height + (player_car ? 2 : 1);

    add_mesh_polygon(COLOR_SHADOW,
        x - half - 2, base_y + 3, x + half + 2, base_y + 3,
        x + half - 1, base_y + 7, x - half + 1, base_y + 7);

    add_polygon(COLOR_BLACK,
        x - half - wheel, base_y - height / 3, x - half + wheel, base_y - height / 3,
        x - half + wheel, base_y + 2, x - half - wheel, base_y + 2);
    add_polygon(COLOR_BLACK,
        x + half - wheel, base_y - height / 3, x + half + wheel, base_y - height / 3,
        x + half + wheel, base_y + 2, x + half - wheel, base_y + 2);

    add_polygon(shade_color(body, 3, 4),
        x - half, base_y - height / 2, x + half, base_y - height / 2,
        x + half - 2, base_y + 1, x - half + 2, base_y + 1);
    add_polygon(body,
        x - roof_half, base_y - height, x + roof_half, base_y - height,
        x + half, base_y - height / 2, x - half, base_y - height / 2);
    add_polygon(COLOR_GLASS,
        x - roof_half + 2, base_y - height + 3,
        x + roof_half - 2, base_y - height + 3,
        x + roof_half, base_y - height / 2 - 1,
        x - roof_half, base_y - height / 2 - 1);
    add_polygon(accent,
        x - half + 2, base_y - height / 3,
        x + half - 2, base_y - height / 3,
        x + half - 3, base_y - height / 3 + 3,
        x - half + 3, base_y - height / 3 + 3);
    add_polygon(body,
        x - half - 2, spoiler_y, x + half + 2, spoiler_y,
        x + half + 2, spoiler_y + 2, x - half - 2, spoiler_y + 2);
}

static void
render_title_scene(void)
{
    const car_spec_t *car = current_car();

    /* Deliberately flat VDP1 composition: bold 32-bit console title card. */
    add_polygon(COLOR_TITLE_BG, 0, 0, SCREEN_WIDTH - 1, 0,
        SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, 0, SCREEN_HEIGHT - 1);
    add_polygon(COLOR_BLACK, 12, 12, 307, 12, 307, 211, 12, 211);
    add_polygon(COLOR_TITLE_PANEL, 17, 17, 302, 17, 302, 207, 17, 207);

    add_polygon(COLOR_TITLE_RED, 17, 17, 302, 17, 296, 22, 23, 22);
    add_polygon(COLOR_TITLE_ORANGE, 27, 25, 293, 25, 289, 28, 31, 28);
    add_polygon(COLOR_TITLE_BLUE, 33, 75, 287, 75, 281, 78, 39, 78);

    /* Alternating chequer band separates logo hierarchy from race diorama. */
    for (int16_t i = 0; i < 20; i++) {
        const int16_t x0 = (int16_t)(20 + i * 14);
        const uint16_t upper = (i & 1) ? COLOR_WHITE : COLOR_BLACK;
        const uint16_t lower = (i & 1) ? COLOR_BLACK : COLOR_WHITE;
        add_polygon(upper, x0, 87, x0 + 14, 87, x0 + 14, 93, x0, 93);
        add_polygon(lower, x0, 93, x0 + 14, 93, x0 + 14, 99, x0, 99);
    }

    /* Neon horizon, angular sun, wire-road and low-poly hero car. */
    add_polygon(COLOR_TITLE_RED, 130, 112, 190, 112, 201, 135, 119, 135);
    add_polygon(COLOR_TITLE_ORANGE, 122, 124, 198, 124, 205, 139, 115, 139);
    add_polygon(COLOR_TITLE_RED, 20, 139, 300, 139, 300, 145, 20, 145);
    add_polygon(COLOR_DARK_ROAD, 133, 139, 187, 139, 271, 207, 49, 207);
    add_polygon(COLOR_TITLE_BLUE, 128, 139, 133, 139, 49, 207, 39, 207);
    add_polygon(COLOR_TITLE_BLUE, 187, 139, 192, 139, 281, 207, 271, 207);
    add_polygon(COLOR_YELLOW, 158, 143, 162, 143, 166, 207, 154, 207);

    for (int16_t i = 0; i < 4; i++) {
        const int16_t y = (int16_t)(151 + i * 13);
        const int16_t spread = (int16_t)(31 + i * 17);
        add_mesh_polygon(COLOR_TITLE_BLUE,
            SCREEN_CENTER_X - spread, y, SCREEN_CENTER_X + spread, y,
            SCREEN_CENTER_X + spread + 12, y + 2,
            SCREEN_CENTER_X - spread - 12, y + 2);
    }

    draw_low_poly_car(SCREEN_CENTER_X, 201, 76, car->color, car->accent, true);

    /* Corner wedges evoke Saturn-era arcade UI without obscuring text. */
    add_polygon(COLOR_TITLE_RED, 17, 105, 42, 105, 17, 130, 17, 130);
    add_polygon(COLOR_YELLOW, 302, 105, 302, 130, 277, 105, 302, 105);
    add_polygon(COLOR_TITLE_BLUE, 17, 202, 45, 202, 38, 207, 17, 207);
    add_polygon(COLOR_TITLE_RED, 275, 202, 302, 202, 302, 207, 282, 207);
}

static void
draw_countdown_digit(int16_t number)
{
    uint16_t segments;
    const int16_t left = 137;
    const int16_t right = 183;
    const int16_t top = 72;
    const int16_t middle = 106;
    const int16_t bottom = 140;
    const int16_t thick = 7;

    if (number == 3) {
        segments = 0x4F; /* A B C D G */
    } else if (number == 2) {
        segments = 0x5B; /* A B D E G */
    } else {
        segments = 0x06; /* B C */
    }

    add_polygon(COLOR_BLACK, 123, 61, 197, 61, 210, 106, 197, 151);
    add_polygon(COLOR_TITLE_RED, 123, 61, 197, 61, 193, 66, 127, 66);
    add_polygon(COLOR_TITLE_RED, 197, 151, 123, 151, 127, 146, 193, 146);

    if ((segments & 0x01) != 0) {
        add_polygon(COLOR_YELLOW, left + thick, top, right - thick, top,
            right - 2, top + thick, left + 2, top + thick);
    }
    if ((segments & 0x02) != 0) {
        add_polygon(COLOR_YELLOW, right - thick, top + thick, right, top + 2,
            right, middle - 2, right - thick, middle - thick);
    }
    if ((segments & 0x04) != 0) {
        add_polygon(COLOR_YELLOW, right - thick, middle + thick, right, middle + 2,
            right, bottom - 2, right - thick, bottom - thick);
    }
    if ((segments & 0x08) != 0) {
        add_polygon(COLOR_YELLOW, left + 2, bottom - thick, right - 2, bottom - thick,
            right - thick, bottom, left + thick, bottom);
    }
    if ((segments & 0x10) != 0) {
        add_polygon(COLOR_YELLOW, left, middle + 2, left + thick, middle + thick,
            left + thick, bottom - thick, left, bottom - 2);
    }
    if ((segments & 0x20) != 0) {
        add_polygon(COLOR_YELLOW, left, top + 2, left + thick, top + thick,
            left + thick, middle - thick, left, middle - 2);
    }
    if ((segments & 0x40) != 0) {
        add_polygon(COLOR_YELLOW, left + 2, middle - thick / 2,
            right - 2, middle - thick / 2, right - thick, middle + thick / 2,
            left + thick, middle + thick / 2);
    }
}

static void
render_rivals(void)
{
    const track_t *track = current_track();
    projected_rival_t projected[RIVAL_COUNT];
    int16_t projected_count = 0;

    for (int16_t i = 0; i < RIVAL_COUNT; i++) {
        const rival_t *rival = &_rivals[i];
        const int32_t wrapped = wrap_progress(rival->progress_q16);
        const int16_t index = (int16_t)(wrapped >> 16);
        const int16_t next_index = (index + 1) & (TRACK_SAMPLE_COUNT - 1);
        const int32_t fraction = wrapped & 0xFFFF;
        const track_point_t *point = &track->points[index];
        const track_point_t *next = &track->points[next_index];
        const int32_t point_x = point->x +
            (((int32_t)next->x - point->x) * fraction >> 16);
        const int32_t point_y = point->y +
            (((int32_t)next->y - point->y) * fraction >> 16);
        const int32_t point_z = point->z +
            (((int32_t)next->z - point->z) * fraction >> 16);
        const int32_t normal_x = point->nx +
            (((int32_t)next->nx - point->nx) * fraction >> 16);
        const int32_t normal_z = point->nz +
            (((int32_t)next->nz - point->nz) * fraction >> 16);
        const int32_t lane_world_16 = rival->lane_q8 / 16;
        const int32_t world_x = point_x + (normal_x * lane_world_16) / TRACK_NORMAL_SCALE;
        const int32_t world_z = point_z + (normal_z * lane_world_16) / TRACK_NORMAL_SCALE;
        int16_t screen_x;
        int16_t screen_y;
        int32_t depth;

        if (!project_world_point(world_x, point_y, world_z, &screen_x, &screen_y, &depth)) {
            continue;
        }
        if (depth > 2800 || screen_y < HORIZON_Y - 4 || screen_y > SCREEN_HEIGHT + 20) {
            continue;
        }

        projected[projected_count].screen_x = screen_x;
        projected[projected_count].screen_y = screen_y;
        projected[projected_count].width =
            (int16_t)clamp_i32((48 * FOCAL_LENGTH) / depth, 3, 28);
        projected[projected_count].rival_index = i;
        projected[projected_count].depth = depth;
        projected_count++;
    }

    /* VDP1 draws in command order. Submit distant cars first. */
    for (int16_t i = 1; i < projected_count; i++) {
        const projected_rival_t value = projected[i];
        int16_t j = i;
        while (j > 0 && projected[j - 1].depth < value.depth) {
            projected[j] = projected[j - 1];
            j--;
        }
        projected[j] = value;
    }

    for (int16_t i = 0; i < projected_count; i++) {
        const rival_t *rival = &_rivals[projected[i].rival_index];
        draw_low_poly_car(projected[i].screen_x, projected[i].screen_y,
            projected[i].width, (uint16_t)rival->color,
            shade_color((uint16_t)rival->color, 5, 4), false);
    }
}

static void
render_player_car(void)
{
    const car_spec_t *car = current_car();
    int16_t body_x = SCREEN_CENTER_X;

    if (_player.drifting) {
        if ((_digital.pressed.raw & PERIPHERAL_DIGITAL_LEFT) != 0) {
            body_x -= 7;
        } else if ((_digital.pressed.raw & PERIPHERAL_DIGITAL_RIGHT) != 0) {
            body_x += 7;
        }
    }

    draw_low_poly_car(body_x, 207, 62, car->color, car->accent, true);

    if (_player.boosting) {
        add_mesh_polygon(COLOR_YELLOW,
            body_x - 12, 209, body_x - 3, 209, body_x - 6, 222, body_x - 10, 222);
        add_mesh_polygon(COLOR_YELLOW,
            body_x + 3, 209, body_x + 12, 209, body_x + 10, 222, body_x + 6, 222);
    }
}

static void
render_text(void)
{
    dbgio_printf("\x1B[H\x1B[2J");

    if (_state == GAME_COPYRIGHT) {
        dbgio_printf("\n\n\n\n\n\n\n\n\n\n"
                     "              @ Copyright\n"
                     "       Eliel Felipe Junior 2026\n");
        return;
    }

    if (_state == GAME_LOGO) {
        return;
    }

    if (_state == GAME_TITLE) {
        dbgio_printf("\n\n\n\n"
                     "          CORRIDA VIRTUAL\n"
                     "             S A T U R N\n"
                     "          LOW POLY RACING\n\n"
                     "          %s\n",
            ((_frame_counter / (_frames_per_second / 2)) & 1) != 0 ?
                "                " : "PRESSIONE START/C");
        return;
    }

    if (_state == GAME_SELECT) {
        dbgio_printf("\n  GARAGEM / SELETOR DE FASE\n"
                     "  =========================\n\n"
                     " %c CARRO : < %-12s >\n"
                     "   VEL %3d  ACEL %3d  DIR %3d\n\n"
                     " %c FASE  : < %-12s >\n"
                     "   MORROS: %s\n\n"
                     " %c CORRER\n\n\n"
                     "  C/START CONFIRMA   B VOLTA\n"
                     "  SETAS NAVEGAM\n",
            _selection_row == 0 ? '>' : ' ', current_car()->name,
            current_car()->max_speed, current_car()->acceleration, current_car()->handling,
            _selection_row == 1 ? '>' : ' ', current_track()->name,
            _selected_track == 0 ? "LEVES" : _selected_track == 1 ? "ALTOS" : "LONGOS",
            _selection_row == 2 ? '>' : ' ');
        return;
    }

    if (_state == GAME_COUNTDOWN) {
        dbgio_printf(" POS 1/6   VOLTA 1/3\n");
        dbgio_printf("\n\n              PREPARE-SE\n");
        return;
    }

    if (_state == GAME_FINISHED) {
        int32_t seconds = _player.race_frames / _frames_per_second;
        dbgio_printf("\n\n\n\n\n"
                     "          CORRIDA CONCLUIDA\n"
                     "          =================\n\n"
                     "          POSICAO: %d/6\n"
                     "          TEMPO: %02ld:%02ld\n\n"
                     "       START/C  REPETIR\n"
                     "       X        SELECIONAR\n",
            _player.place, (long)(seconds / 60), (long)(seconds % 60));
        return;
    }

    int32_t speed = _player.speed_q8 / Q8_ONE;
    int32_t seconds = _player.race_frames / _frames_per_second;
    int16_t boost_blocks = (int16_t)((_player.boost_q8 * 10) /
        (_player.boost_capacity_q8 > 0 ? _player.boost_capacity_q8 : 1));
    char boost_bar[11];
    for (int16_t i = 0; i < 10; i++) {
        boost_bar[i] = i < boost_blocks ? '#' : '-';
    }
    boost_bar[10] = '\0';

    dbgio_printf(" POS %d/6  VOLTA %d/3  %02ld:%02ld\n"
                 " VEL %03ld  NITRO [%s]%s%s\n",
        _player.place,
        clamp_i32(_player.lap + 1, 1, LAPS_TO_WIN),
        (long)(seconds / 60), (long)(seconds % 60),
        (long)speed, boost_bar,
        _player.drafting ? " VACUO" : "",
        _player.drifting ? " DRIFT" : "");

    if (_state == GAME_PAUSED) {
        dbgio_printf("\n\n\n\n\n\n\n\n\n"
                     "              PAUSADO\n"
                     "          START CONTINUA\n");
    }
}

static void
render_frame(void)
{
    begin_commands();
    if (_state == GAME_COPYRIGHT) {
        add_polygon(COLOR_BLACK, 0, 0, SCREEN_WIDTH - 1, 0,
            SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, 0, SCREEN_HEIGHT - 1);
    } else if (_state == GAME_LOGO) {
        add_logo_sprite();
    } else if (_state == GAME_TITLE) {
        render_title_scene();
    } else {
        render_world();
    }

    if (_state != GAME_COPYRIGHT && _state != GAME_LOGO &&
        _state != GAME_TITLE && _state != GAME_SELECT) {
        render_rivals();
        render_player_car();
    }

    if (_state == GAME_COUNTDOWN) {
        const int16_t beat_frames = (2 * _frames_per_second) / 5;
        const int16_t number = (int16_t)(((_countdown_frames - 1) /
            beat_frames) + 1);
        draw_countdown_digit((int16_t)clamp_i32(number, 1, 3));
    }

    end_commands();
    render_text();

    dbgio_flush();
    vdp1_sync_cmdt_list_put(_cmdt_list, 0);
    vdp1_sync_render();
    vdp1_sync();
    vdp1_sync_wait();
    vdp2_sync();
    vdp2_sync_wait();
}

int
main(void)
{
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2);
    dbgio_dev_font_load();

    _cmdt_list = vdp1_cmdt_list_alloc(MAX_COMMANDS);
    (void)memset(_cmdt_list->cmdts, 0x00, sizeof(vdp1_cmdt_t) * MAX_COMMANDS);

    vdp1_vram_partitions_t vram_partitions;
    vdp1_vram_partitions_get(&vram_partitions);
    _logo_tex_base = (vdp1_vram_t)vram_partitions.texture_base;
    const uint32_t logo_size = (uint32_t)(asset_logo_tex_end - asset_logo_tex);
    assert(logo_size == LOGO_TEXTURE_SIZE);
    scu_dma_transfer(0, (void *)_logo_tex_base, asset_logo_tex, logo_size);
    scu_dma_transfer_wait(0);

    while (true) {
        update_input();
        render_frame();
        _frame_counter++;
    }

    return 0;
}

void
user_init(void)
{
    cd_block_init();
    smpc_peripheral_init();

    if (vdp2_tvmd_tv_standard_get() == VDP2_TVMD_TV_STANDARD_PAL) {
        _frames_per_second = 50;
        _frame_scale_q8 = (60 * Q8_ONE) / 50;
    }

    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE,
        VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE),
        color_value(0xC8E8));
    vdp2_sprite_priority_set(0, 6);

    vdp1_vram_partitions_set(MAX_COMMANDS, LOGO_TEXTURE_SIZE, 0, 0);

    vdp1_env_t env;
    vdp1_env_default_init(&env);
    env.erase_color = color_value(0xC8E8);
    vdp1_env_set(&env);
    vdp1_sync_interval_set(1);

    vdp_sync_vblank_out_set(_vblank_out_handler, NULL);
    vdp2_tvmd_display_set();
    vdp2_sync();
    vdp2_sync_wait();
}

static void
_vblank_out_handler(void *work __unused)
{
    smpc_peripheral_intback_issue();
}
