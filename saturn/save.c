/* Best times in the console's backup RAM. Without it, or with it full, the records last until power off. */
#include <string.h>

#include "game.h"

#define SAVE_NAME "CORRIDAVIRT"
#define LW_BUP LWRAM(0x000F0000)         /* work area of the BIOS backup library, unused by the game */

save_t save;

static bool _ready;
static bup_devices_t _devices;

static void
clear(void)
{
        (void)memset(&save, 0, sizeof(save));
        (void)memcpy(save.magic, "CVS2", 4);
}

void
save_init(void)
{
        bup_stat_t st;
        bup_directory_t dir;

        clear();
        bup_init((bup_t *)LW_BUP, &_devices);
        if ((int)_devices.internal.device < 0 || bup_status(BUP_DEVICE_INTERNAL, sizeof(save), &st) != BUP_OK) {
                return;                 /* never format it: other games' saves are there */
        }
        _ready = true;
        if (bup_dir(BUP_DEVICE_INTERNAL, SAVE_NAME, 1, &dir) < 1 || dir.data_size != sizeof(save)) {
                return;
        }

        bool good = bup_read(BUP_DEVICE_INTERNAL, SAVE_NAME, &save) == BUP_OK && memcmp(save.magic, "CVS2", 4) == 0;

        for (int i = 0; good && i < TRACK_COUNT; i++) {
                good = save.best_race[i] >= 0 && save.best_lap[i] >= 0;
        }
        if (!good) {
                clear();
        }
}

void
save_write(void)
{
        bup_stat_t st;
        bup_directory_t dir;

        if (!_ready || (bup_dir(BUP_DEVICE_INTERNAL, SAVE_NAME, 1, &dir) < 1 &&
            (bup_status(BUP_DEVICE_INTERNAL, sizeof(save), &st) != BUP_OK || st.data_num < 1))) {
                return;
        }
        (void)memset(&dir, 0, sizeof(dir));
        (void)strcpy(dir.filename, SAVE_NAME);
        (void)strcpy(dir.comment, "RECORDES");
        dir.language = BUP_LANG_ENGLISH;
        dir.data_size = sizeof(save);
        (void)bup_write(BUP_DEVICE_INTERNAL, &dir, &save, BUP_WRITE_MODE_OVERWRITE);
}
