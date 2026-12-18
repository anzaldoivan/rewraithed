#ifndef REWRAITHED_SETTINGS_INTERNAL_H
#define REWRAITHED_SETTINGS_INTERNAL_H

#include <stdio.h>

#include "settings.h"

int port_settings_write(FILE *file, const PortSettings *settings);
#ifndef _WIN32
void port_settings_display_defaults(PortSettings *settings);
#endif

#endif
