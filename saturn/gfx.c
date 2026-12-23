/* Video. VDP1 draws the 3D scene as flat polygons, NBG0 is a 256-colour bitmap for text above it, and the back screen
 * holds one colour per line: a smooth sky that costs no drawing time. */
#include <string.h>

#include "game.h"
#include "generated/font.h"

#define MAX_COMMANDS 800
#define LOGO_BYTES (SCREEN_W * SCREEN_H * 2)
#define PITCH 512
#define TEXT_VRAM VDP2_VRAM_ADDR(0, 0)
#define BACK_VRAM VDP2_VRAM_ADDR(3, 0x1F000)
#define BACK ((volatile uint16_t *)BACK_VRAM)
#define TEXT_PAL ((volatile uint16_t *)VDP2_CRAM_MODE_1_OFFSET(0, 0, 0))

extern uint8_t asset_logo_tex[], asset_logo_tex_end[];

static vdp1_cmdt_list_t *_lists[2], *_list; /* one is drawn by VDP1 while the next is written */
static bool _cut;                       /* a new screen: text, sky and scene must change at once */
static vdp1_vram_t _logo;
static int _count;
static uint8_t _canvas[SCREEN_H][SCREEN_W] __aligned(16);
static int _dirty0 = SCREEN_H, _dirty1;
static rgb1555_t _back[SCREEN_H] __aligned(16);
static bool _sky_new;

uint16_t
gfx_mix(uint16_t a, uint16_t b, int k)
{
        const int r = ((a & 31) * (32 - k) + (b & 31) * k) >> 5;
        const int g = ((a >> 5 & 31) * (32 - k) + (b >> 5 & 31) * k) >> 5;
        const int l = ((a >> 10 & 31) * (32 - k) + (b >> 10 & 31) * k) >> 5;

        return RGB5(r, g, l);
}

static int
limit(int v)
{
        return v < -1000 ? -1000 : v > 1000 ? 1000 : v;
}

static void
polygon(uint16_t c, bool mesh, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3)
{
        if (_count >= MAX_COMMANDS - 1 ||
            (x0 < 0 && x1 < 0 && x2 < 0 && x3 < 0) || (y0 < 0 && y1 < 0 && y2 < 0 && y3 < 0) ||
            (x0 >= SCREEN_W && x1 >= SCREEN_W && x2 >= SCREEN_W && x3 >= SCREEN_W) ||
            (y0 >= SCREEN_H && y1 >= SCREEN_H && y2 >= SCREEN_H && y3 >= SCREEN_H)) {
                return;
        }

        vdp1_cmdt_t *const cmd = &_list->cmdts[_count++];
        const int16_vec2_t v[4] = {
                INT16_VEC2_INITIALIZER(limit(x0), limit(y0)), INT16_VEC2_INITIALIZER(limit(x1), limit(y1)),
                INT16_VEC2_INITIALIZER(limit(x2), limit(y2)), INT16_VEC2_INITIALIZER(limit(x3), limit(y3))
        };
        const vdp1_cmdt_draw_mode_t mode = { .mesh_enable = mesh };
        rgb1555_t color;

        color.raw = c;
        vdp1_cmdt_polygon_set(cmd);
        vdp1_cmdt_color_set(cmd, color);
        vdp1_cmdt_draw_mode_set(cmd, mode);
        vdp1_cmdt_vtx_set(cmd, v);
}

void
gfx_quad(uint16_t c, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3)
{
        polygon(c, false, x0, y0, x1, y1, x2, y2, x3, y3);
}

void
gfx_mesh(uint16_t c, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3)
{
        polygon(c, true, x0, y0, x1, y1, x2, y2, x3, y3);
}

void
gfx_rect(uint16_t c, int x, int y, int w, int h)
{
        polygon(c, false, x, y, x + w - 1, y, x + w - 1, y + h - 1, x, y + h - 1);
}

/* a hole down to the sky: with free-running swaps VDP1 has no time to erase the whole frame by itself */
void
gfx_clear(int y)
{
        const vdp1_cmdt_draw_mode_t mode = { .trans_pixel_disable = true, .end_code_disable = true };

        gfx_rect(0, 0, y, SCREEN_W, SCREEN_H - y);
        vdp1_cmdt_draw_mode_set(&_list->cmdts[_count - 1], mode);
}

void
gfx_logo(void)
{
        const vdp1_cmdt_draw_mode_t mode = {
                .color_mode = VDP1_CMDT_CM_RGB_32768, .trans_pixel_disable = true, .pre_clipping_disable = true
        };
        vdp1_cmdt_t *const cmd = &_list->cmdts[_count++];

        vdp1_cmdt_normal_sprite_set(cmd);
        vdp1_cmdt_draw_mode_set(cmd, mode);
        vdp1_cmdt_char_size_set(cmd, SCREEN_W, SCREEN_H);
        vdp1_cmdt_char_base_set(cmd, _logo);
        cmd->cmd_xa = 0;
        cmd->cmd_ya = 0;
}

void
gfx_sky(uint16_t top, uint16_t horizon, uint16_t ground, int y)
{
        for (int i = 0; i < SCREEN_H; i++) {
                const int k = (i * 64 / y + (i & 1)) >> 1;      /* odd lines are half a step ahead: smoother on a CRT */

                _back[i].raw = i < y ? gfx_mix(top, horizon, k) : ground;
        }
        _sky_new = true;
}

void
gfx_begin(void)
{
        static const int16_vec2_t clip = INT16_VEC2_INITIALIZER(SCREEN_W - 1, SCREEN_H - 1);
        static const int16_vec2_t origin = INT16_VEC2_INITIALIZER(0, 0);

        vdp1_cmdt_system_clip_coord_set(&_list->cmdts[0]);
        vdp1_cmdt_vtx_system_clip_coord_set(&_list->cmdts[0], clip);
        vdp1_cmdt_local_coord_set(&_list->cmdts[1]);
        vdp1_cmdt_vtx_local_coord_set(&_list->cmdts[1], origin);
        _count = 2;
}

static void
upload(void)
{
        if (_sky_new) {
                _sky_new = false;
                for (int i = 0; i < SCREEN_H; i++) {
                        BACK[i] = _back[i].raw;
                }
        }
        for (int y = _dirty0; y < _dirty1; y++) {
                scu_dma_transfer(0, (void *)(TEXT_VRAM + y * PITCH), _canvas[y], SCREEN_W);
                scu_dma_transfer_wait(0);
        }
        _dirty0 = SCREEN_H;
        _dirty1 = 0;
}

void
gfx_end(void)
{
        vdp1_cmdt_end_set(&_list->cmdts[_count++]);
        _list->count = _count;
        vdp1_sync_wait();               /* the picture before this one */
        if (!_cut) {
                upload();
        }
        vdp1_sync_cmdt_list_put(_list, 0);
        vdp1_sync_render();
        vdp1_sync();
        if (_cut) {
                vdp1_sync_wait();
                upload();
                _cut = false;
        }
        _list = _list == _lists[0] ? _lists[1] : _lists[0];
}

/* ---- text ---- */

static void
dirty(int y, int h)
{
        if (y < _dirty0) {
                _dirty0 = y < 0 ? 0 : y;
        }
        if (y + h > _dirty1) {
                _dirty1 = y + h > SCREEN_H ? SCREEN_H : y + h;
        }
}

void
text_erase(int x, int y, int w, int h)
{
        dirty(y, h);
        for (int j = y; j < y + h && j < SCREEN_H; j++) {
                (void)memset(&_canvas[j][x], T_CLEAR, w);
        }
}

void
text_clear(void)
{
        text_erase(0, 0, SCREEN_W, SCREEN_H);
        _cut = true;
}

void
text_dot(int x, int y, text_color_t c)
{
        dirty(y, 2);
        _canvas[y][x] = _canvas[y][x + 1] = _canvas[y + 1][x] = _canvas[y + 1][x + 1] = c;
}

/* the source is UTF-8 and the font is Latin-1 */
static uint8_t
next_char(const char **s)
{
        const uint8_t c = *(*s)++;

        return c < 0xC0 ? c : (uint8_t)((c & 3) << 6 | (*(*s)++ & 0x3F));
}

int
text_width(const char *s, int scale)
{
        int w = 0;

        while (*s != '\0') {
                const int g = font_width[next_char(&s)];

                w += g > 0 ? (g + 1) * scale : 0;
        }
        return w > 0 ? w - scale : 0;
}

static void
glyph(int x, int y, const uint16_t *bits, int c, int scale)
{
        for (int j = 0; j < FONT_ROWS * scale; j++) {
                const int row = j / scale;
                const uint8_t v = c < T_FIRE ? c : c + (row > 2 ? (row - 3) * 2 : 0);

                if (y + j < 0 || y + j >= SCREEN_H) {
                        continue;
                }
                for (int i = 0, b = bits[row]; (b & 0xFFFF) != 0; i++, b <<= 1) {
                        if ((b & 0x8000) != 0) {
                                for (int k = 0; k < scale; k++) {
                                        const int px = x + i * scale + k;

                                        if (px >= 0 && px < SCREEN_W) {
                                                _canvas[y + j][px] = v > c + 15 && c >= T_FIRE ? c + 15 : v;
                                        }
                                }
                        }
                }
        }
}

/* every letter gets a dark edge, so it reads over sky, road or grass on a CRT */
int
text_put(int x, int y, const char *s, text_color_t c, int scale)
{
        static const int8_t edge[8][2] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
        const char *p = s;
        int at = x;

        dirty(y - 1, FONT_ROWS * scale + 3);
        while (*p != '\0') {
                const uint8_t ch = next_char(&p);

                for (int e = 0; e < 8; e++) {
                        glyph(at + edge[e][0], y + edge[e][1], font_bits[ch], T_INK, scale);
                }
                if (scale > 1) {
                        glyph(at + 2, y + 2, font_bits[ch], T_INK, scale);
                }
                at += font_width[ch] > 0 ? (font_width[ch] + 1) * scale : 0;
        }
        for (at = x; *s != '\0';) {
                const uint8_t ch = next_char(&s);

                glyph(at, y, font_bits[ch], c, scale);
                at += font_width[ch] > 0 ? (font_width[ch] + 1) * scale : 0;
        }
        return at;
}

void
text_center(int y, const char *s, text_color_t c, int scale)
{
        (void)text_put(CENTER_X - text_width(s, scale) / 2, y, s, c, scale);
}

void
text_right(int x, int y, const char *s, text_color_t c, int scale)
{
        (void)text_put(x - text_width(s, scale), y, s, c, scale);
}

void
gfx_init(void)
{
        static const uint16_t flat[8] = {
                0, RGB5(1, 1, 4), RGB5(31, 31, 31), RGB5(31, 28, 4), RGB5(20, 21, 24), RGB5(31, 6, 4), RGB5(8, 27, 31), RGB5(8, 29, 10)
        };
        const vdp2_scrn_bitmap_format_t format = {
                .scroll_screen = VDP2_SCRN_NBG0,
                .ccc = VDP2_SCRN_CCC_PALETTE_256,
                .bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X256,
                .palette_base = (vdp2_cram_t)TEXT_PAL,
                .bitmap_base = TEXT_VRAM
        };
        vdp2_vram_cycp_t cycp;
        vdp1_env_t env;
        vdp1_vram_partitions_t parts;

        vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
        for (int bank = 0; bank < 4; bank++) {
                cycp.pt[bank].raw = 0xEEEEEEEE;
        }
        cycp.pt[0].t0 = cycp.pt[0].t1 = VDP2_VRAM_CYCP_CHPNDR_NBG0;
        vdp2_cram_mode_set(1);
        vdp2_vram_cycp_set(&cycp);
        vdp2_scrn_bitmap_format_set(&format);
        vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 7);
        vdp2_sprite_priority_set(0, 6);
        vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0);
        for (int i = 0; i < 8; i++) {
                TEXT_PAL[i] = flat[i];
        }
        for (int i = 0; i < 16; i++) {
                TEXT_PAL[T_FIRE + i] = gfx_mix(RGB5(31, 30, 8), RGB5(31, 8, 2), i * 2);
                TEXT_PAL[T_ICE + i] = gfx_mix(RGB5(31, 31, 31), RGB5(4, 17, 31), i * 2);
        }

        vdp1_vram_partitions_set(MAX_COMMANDS, LOGO_BYTES, 0, 0);
        vdp1_env_default_init(&env);
        env.erase_color.raw = 0;        /* transparent: the back screen shows through */
        vdp1_env_set(&env);
        vdp1_sync_interval_set(-1);     /* swap when the drawing is done, never in the middle of it */
        for (int i = 0; i < 2; i++) {
                _lists[i] = vdp1_cmdt_list_alloc(MAX_COMMANDS);
                (void)memset(_lists[i]->cmdts, 0, sizeof(vdp1_cmdt_t) * MAX_COMMANDS);
        }
        _list = _lists[0];
        vdp1_vram_partitions_get(&parts);
        _logo = (vdp1_vram_t)parts.texture_base;
        assert(asset_logo_tex_end - asset_logo_tex == LOGO_BYTES);
        scu_dma_transfer(0, (void *)_logo, asset_logo_tex, LOGO_BYTES);
        scu_dma_transfer_wait(0);
        vdp2_scrn_back_buffer_set(BACK_VRAM, _back, SCREEN_H);
        text_clear();
        gfx_sky(RGB5(0, 0, 0), RGB5(0, 0, 0), RGB5(0, 0, 0), SCREEN_H);
        vdp2_sync();                    /* its registers never change again */
        vdp2_sync_wait();
}
