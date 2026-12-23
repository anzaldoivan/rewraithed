/*
 * -uncut: the music of the Lost Levels that name none, where the game fades
 * the music out (SOUND_ProcessMusicLoad).
 *
 *  - Kain's Retreat: "kn", Kain's. No disc has a music of the Retreat's own,
 *    so this is a choice.
 *  - The Smokestack: "ml", April's "morlock1", which the retail game plays
 *    around the lighthouse.
 *  - The forges: "al" with the forge's unit flag, as the disc's aluka47. No
 *    other music has a part for that flag.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "uncut_lost_music.h"

#define L_UNIT_FLAGS    0xCC    /* Level.unitFlags */
#define L_MUSIC         0xF4    /* Level.dynamicMusicName */

#define FLAG_FORGE      0x100   /* ProcessInteractiveMusic */

static const struct
{
    const char *area;
    const char *music;
    long flags;         /* join the unit's */
    char units[32];     /* its units' numbers, then 0 */
} areas[] =
{
    { "treat", "kn", 0, { 10, 11, 12, 13, 14 } },
    { "retreat", "kn", 0, { 1, 2, 3, 4, 5, 6, 7, 8, 9 } },
    { "lair", "ml", 0, { 1, 2, 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 19, 20, 21, 23, 24, 25, 26, 27, 28, 29,
                         30, 31, 32, 33, 35 } },
    { "mrlock", "ml", 0, { 3, 4, 5, 6, 9, 10, 11, 12, 13 } },
    { "aluka", "al", FLAG_FORGE, { 13 } },
    { "cathy", "al", FLAG_FORGE, { 44 } },
    { "forge", "al", FLAG_FORGE, { 6 } },
    { "huba", "al", FLAG_FORGE, { 12 } },
};

void uncut_lost_music(UncutReadFile read, UncutAddFile add)
{
    int i;
    const char *unit;

    for (i = 0; i < (int)(sizeof(areas) / sizeof(areas[0])); i++)
    {
        for (unit = areas[i].units; *unit != 0; unit++)
        {
            unsigned char *in, *out;
            long size, at;
            char path[64];
            Drm d;

            snprintf(path, sizeof(path), "\\kain2\\area\\%s\\bin\\%s%d.drm", areas[i].area, areas[i].area, *unit);

            if ((in = read(NULL, path, &size)) == NULL)
            {
                continue;
            }

            /* an edited unit can name its own music */
            if (level_load(&d, in, size) && (g32(&d, L_MUSIC) == 0))
            {
                at = append(&d, 4);
                p16(&d, at, areas[i].music[0] | (areas[i].music[1] << 8));
                p32(&d, L_MUSIC, at);
                add_reloc(&d, L_MUSIC);
                p32(&d, L_UNIT_FLAGS, g32(&d, L_UNIT_FLAGS) | areas[i].flags);

                if (!d.bad && ((out = drm_save(&d, &size)) != NULL))
                {
                    add(NULL, path, out, size);
                    free(out);
                }
            }

            drm_free(&d);
            free(in);
        }
    }
}
