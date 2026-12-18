#ifndef REWRAITHED_CONTROL_LABELS_H
#define REWRAITHED_CONTROL_LABELS_H

#include <stddef.h>

#include "settings.h"

static const wchar_t *const action_labels[BIND_COUNT] = {
    L"Up",          L"Down",   L"Left",       L"Right",   L"Jump",      L"Feed",       L"Attack",
    L"Telekinesis", L"Crouch", L"Look Right", L"Stealth", L"Look Left", L"Glyph Menu", L"Pause Menu",
};

static const wchar_t *const mouse_button_labels[MOUSE_BUTTON_COUNT] = {
    L"None", L"Left Mouse", L"Middle Mouse", L"Right Mouse", L"Mouse 4", L"Mouse 5",
};

static const wchar_t *const button_labels[JOY_BUTTON_COUNT] = {
    L"None",    L"A / Cross", L"B / Circle", L"X / Square",       L"Y / Triangle",      L"LB / L1",
    L"RB / R1", L"LT / L2",   L"RT / R2",    L"Left Stick Press", L"Right Stick Press", L"Back / Select",
    L"Start",   L"D-Pad Up",  L"D-Pad Down", L"D-Pad Left",       L"D-Pad Right",
};

#endif
