/*
 * Where the launcher and the game find the user's own game files: each kind
 * has a folder next to the executables ("disc", "proto", "dreamcast",
 * "movies", "sr2", "remaster"), unless the user chose another one when the launcher
 * asked ([Folders] in rewraithed.ini).
 */
#ifndef REWRAITHED_GAME_FOLDERS_H
#define REWRAITHED_GAME_FOLDERS_H

#include <stddef.h>

enum
{
    FOLDER_DISC,        /* the US release's disc image (rewraithed.exe) */
    FOLDER_JULY14,      /* the July 14 prototype's disc image (rewraithed-jly14.exe);
                           by default "1999-07-14" in the proto folder */
    FOLDER_PROTO,       /* the prototypes: their archives, or folders named by date */
    FOLDER_DREAMCAST,   /* the Dreamcast disc (.gdi and its tracks) */
    FOLDER_MOVIES,      /* the PC disc's .rpl movies, or its image */
    FOLDER_SR2,         /* Soul Reaver 2's PlayStation 2 disc image */
    FOLDER_REMASTER,    /* Soul Reaver 1 & 2 Remastered, when Steam does not have it */
    FOLDER_COUNT
};

#define FOLDER_PATH 260

/* the ini keys of [Folders] */
extern const char *const game_folder_keys[FOLDER_COUNT];

/* the folder to look in: the one chosen, else the default */
void game_folder(int which, char *out, size_t size);

/* the folder next to the executables */
void game_folder_default(int which, char *out, size_t size);

#endif
