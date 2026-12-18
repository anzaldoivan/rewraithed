/* Load libc and SDL before the game prefix neutralizes MIPS asm/attributes.
 * PsyCross also ships a strings.h, so use SDL for case folding. */
#ifndef REWRAITHED_LINUX_CRT_H
#define REWRAITHED_LINUX_CRT_H

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#define _stricmp SDL_strcasecmp
#define _strnicmp SDL_strncasecmp
#define _fseeki64 fseeko
#define _ftelli64 ftello

#endif
