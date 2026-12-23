/* The debug menu (DEBUG.c, draw_menu) draws a constant line and a line of two rows. */
#include <assert.h>
#include <string.h>

#include "Game/DEBUG.h"

void draw_menu(GameTracker *gt, DebugMenuLine *menu);

static char printed[32];

void FONT_SetCursor(short x, short y)
{
}

void FONT_Print(const char *fmt, ...)
{
    strcat(printed, fmt);
}

int main(void)
{
    char rows[] = "two\nrows";
    DebugMenuLine menu[] = {
        {DEBUG_LINE_TYPE_ACTION, 0, 0, "constant"},
        {DEBUG_LINE_TYPE_ACTION, 0, 0, rows},
        {DEBUG_LINE_TYPE_ENDLIST},
    };

    draw_menu(NULL, menu);

    assert(strcmp(printed, ">constanttworows") == 0);

    return 0;
}
