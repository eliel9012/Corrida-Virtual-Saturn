/* Engine, tyres and beeps straight on the SCSP, without a 68000 program, plus the CD track for music. */
#include <string.h>

#include "game.h"
#include "generated/audio.h"

#define SOUND_RAM ((volatile uint16_t *)0x25A00000UL)
#define SLOT(n, r) (*(volatile uint16_t *)(0x25B00000UL + (n) * 0x20 + (r)))
#define SCSP_MASTER (*(volatile uint16_t *)0x25B00400UL)

#define ENGINE 0
#define SKID 1
#define BEEP 2
#define KEY_ON 0x1800                   /* key on + execute */
#define KEY_OFF 0x1000
#define LOOP_8BIT 0x0030

static const struct {
        uint16_t at, length;
} _wave[3] = { { 0x1000, 128 }, { 0x2000, 4096 }, { 0x1800, 32 } };

static bool _playing[3];
static int _beep;

static void
slot_volume(int slot, int level)        /* 0 loudest .. 255 silent */
{
        SLOT(slot, 0x0C) = level;
}

static void
slot_pitch(int slot, int octave, int fraction)
{
        SLOT(slot, 0x10) = (octave & 15) << 11 | (fraction & 0x3FF);
}

static void
slot_key(int slot, bool on)
{
        if (on != _playing[slot]) {
                _playing[slot] = on;
                SLOT(slot, 0x00) = LOOP_8BIT | (on ? KEY_ON : KEY_OFF);
        }
}

void
sound_init(void)
{
        uint32_t noise = 0x1234567;

        smpc_smc_sndoff_call();
        SCSP_MASTER = 0x020F;           /* 4 Mbit of RAM, full volume */
        for (int s = 0; s < 32; s++) {
                SLOT(s, 0x00) = 0;
                SLOT(s, 0x0C) = 0xFF;
                SLOT(s, 0x16) = 0;
        }
        SLOT(0, 0x00) = KEY_OFF;

        /* engine: an uneven saw with a second cylinder; tyres: noise; beep: square */
        for (int i = 0; i < 128; i += 2) {
                const int a = (i * 2 & 127) - 64 + (i < 40 ? 48 : -14), b = ((i + 1) * 2 & 127) - 64 + (i < 40 ? 48 : -14);

                SOUND_RAM[(_wave[ENGINE].at + i) / 2] = (a & 255) << 8 | (b & 255);
        }
        for (int i = 0; i < 4096; i += 2) {
                noise = noise * 1103515245 + 12345;
                SOUND_RAM[(_wave[SKID].at + i) / 2] = noise >> 16;
        }
        for (int i = 0; i < 32; i += 2) {
                SOUND_RAM[(_wave[BEEP].at + i) / 2] = i < 16 ? 0x6060 : 0xA0A0;
        }
        for (int s = 0; s < 3; s++) {
                SLOT(s, 0x02) = _wave[s].at;
                SLOT(s, 0x04) = 0;
                SLOT(s, 0x06) = _wave[s].length;
                SLOT(s, 0x08) = 0x001F;         /* attack at once, then hold */
                SLOT(s, 0x0A) = 0x001F;
                SLOT(s, 0x0E) = 0;
                SLOT(s, 0x12) = 0;
                SLOT(s, 0x14) = 0;
                SLOT(s, 0x16) = 0xA000;         /* direct output, centre */
        }
        slot_pitch(BEEP, -1, 0);
        slot_pitch(SKID, -1, 200);
        SLOT(16, 0x16) = 0x00FF;        /* the CD, left and right, at full level */
        SLOT(17, 0x16) = 0x00EF;
}

void
sound_engine(int speed, bool on)
{
        /* four gears: the note climbs and drops at every change */
        const int gear = speed < 28 ? 0 : speed < 52 ? 1 : speed < 78 ? 2 : 3;
        static const uint8_t base[4] = { 0, 14, 32, 52 };
        const int rev = 700 + (speed - base[gear]) * (24 - gear * 4);   /* 1024 = one octave up */

        slot_pitch(ENGINE, -3 + (rev >> 10), rev & 0x3FF);
        slot_volume(ENGINE, 12);
        slot_key(ENGINE, on);
}

void
sound_skid(bool on)
{
        slot_volume(SKID, 26);
        slot_key(SKID, on);
}

void
sound_beep(bool high)
{
        slot_pitch(BEEP, high ? 0 : -1, 0);
        slot_volume(BEEP, 36);
        slot_key(BEEP, false);
        slot_key(BEEP, true);
        _beep = high ? 24 : 12;
}

void
sound_tick(void)
{
        if (_beep > 0 && --_beep == 0) {
                slot_key(BEEP, false);
        }
}

void
sound_music(bool on)
{
        if (RACE_AUDIO_START_FAD <= 0 || RACE_AUDIO_SECTORS <= 0) {
                return;
        }
        if (on) {
                (void)cd_block_cmd_disk_play(0x0F, RACE_AUDIO_START_FAD, RACE_AUDIO_SECTORS);   /* repeats for ever */
        } else {
                (void)cd_block_cmd_disk_seek(RACE_AUDIO_START_FAD);
        }
}
