#ifndef REWRAITHED_OPTIONS_H
#define REWRAITHED_OPTIONS_H

#include "settings.h"

typedef struct
{
    int w;
    int h;
} Resolution;

/* common 4:3, 16:9, 16:10 and 5:4 sizes, largest first */
static const Resolution resolutions[] = {
    {1920, 1080}, {1680, 1050}, {1600, 1024}, {1600, 900}, {1440, 1080}, {1440, 900}, {1366, 768}, {1360, 768},
    {1280, 1024}, {1280, 960},  {1280, 800},  {1280, 768}, {1280, 720},  {1176, 664}, {1152, 864}, {1024, 768},
    {960, 720},   {800, 600},   {720, 576},   {720, 480},  {640, 480},   {320, 240},
};

static const int display_order[] = {DISPLAY_FULLSCREEN, DISPLAY_WINDOWED, DISPLAY_BORDERLESS};
static const int port_samples[] = {0, 2, 4, 8};
static const int port_rates[] = {30, 60};

#endif
