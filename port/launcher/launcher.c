/*
 * Rewraithed launcher: edits rewraithed.ini (shared with the game, see
 * port/shared/settings.c) and starts the game from the same folder:
 * rewraithed.exe (Retail) or rewraithed-jly14.exe (July 14), as Game
 * Version says.
 *
 * Left panel: video options. Right panel: game options and the Controls
 * window. Yes/No options are pairs of check squares of which one is set.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <string.h>

#include "settings.h"
#include "dc_disc.h"
#include "proto_disc.h"
#include "pc_disc.h"
#include "areas.h"
#include "controls.h"
#include "joystick.h"
#include "qols.h"
#include "ra_window.h"
#include "earlier.h"
#include "lost_levels.h"
#include "mods_window.h"
#include "update.h"

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

enum
{
    ID_DISPLAY = 100, ID_RESOLUTION, ID_SCALING, ID_RENDERER,
    ID_VSYNC_YES, ID_VSYNC_NO, ID_PILLAR_YES, ID_PILLAR_NO, ID_PGXP_YES, ID_PGXP_NO,
    ID_FILTERING, ID_AA, ID_AREA,
    ID_SKIP, ID_DITHER, ID_PRELOAD_YES, ID_PRELOAD_NO, ID_DEBUG_YES, ID_DEBUG_NO,
    ID_LOG_YES, ID_LOG_NO, ID_DISCORD_YES, ID_DISCORD_NO, ID_DC_YES, ID_DC_NO, ID_PROTO_YES, ID_PROTO_NO, ID_MOV_DC, ID_MOV_PC, ID_MOV_PSX, ID_NOLB_YES, ID_NOLB_NO, ID_FPS, ID_CONTROLS, ID_JOYSTICK,
    ID_PARAMS, ID_PLAY, ID_UPDATE, ID_QOLS, ID_ACHIEVEMENTS, ID_FOCUS, ID_LOAD_EARLIER, ID_LOAD_LOST, ID_MODS, ID_BLEND, ID_GAME_VERSION,
    ID_EDITOR,
};

typedef struct { int w, h; } Resolution;

/* common 4:3, 16:9, 16:10 and 5:4 sizes, largest first */
static const Resolution resolutions[] = {
    { 1920, 1080 }, { 1680, 1050 }, { 1600, 1024 }, { 1600, 900 }, { 1440, 1080 }, { 1440, 900 },
    { 1366, 768 }, { 1360, 768 }, { 1280, 1024 }, { 1280, 960 }, { 1280, 800 }, { 1280, 768 },
    { 1280, 720 }, { 1176, 664 }, { 1152, 864 }, { 1024, 768 }, { 960, 720 }, { 800, 600 },
    { 720, 576 }, { 720, 480 }, { 640, 480 }, { 320, 240 },
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

/* The Resolution list: each size above, once per refresh rate the monitor
 * offers at it (fullscreen sets that rate), or once without a rate when the
 * monitor has no mode of that size (a window can still have it). */
#define MAX_LIST_ENTRIES 256

typedef struct { int w, h, refresh; } ResolutionEntry;

static ResolutionEntry resolution_list[MAX_LIST_ENTRIES];
static int resolution_count;

static void build_resolution_list(void)
{
    static int rates[MAX_LIST_ENTRIES];
    int i;

    resolution_count = 0;

    for (i = 0; i < COUNT(resolutions); i++)
    {
        DEVMODEW mode;
        DWORD m;
        int count = 0;
        int a;
        int b;

        memset(&mode, 0, sizeof(mode));
        mode.dmSize = sizeof(mode);

        for (m = 0; EnumDisplaySettingsW(NULL, m, &mode); m++)
        {
            int rate = (int)mode.dmDisplayFrequency;
            int known = 0;

            if (((int)mode.dmPelsWidth != resolutions[i].w) || ((int)mode.dmPelsHeight != resolutions[i].h) || (rate <= 1))
            {
                continue;
            }

            for (a = 0; a < count; a++)
            {
                known |= (rates[a] == rate);
            }

            if (!known && (count < MAX_LIST_ENTRIES))
            {
                rates[count++] = rate;
            }
        }

        /* highest rate first */
        for (a = 0; a < count; a++)
        {
            for (b = a + 1; b < count; b++)
            {
                if (rates[b] > rates[a])
                {
                    int t = rates[a];

                    rates[a] = rates[b];
                    rates[b] = t;
                }
            }
        }

        if (count == 0)
        {
            rates[count++] = 0;
        }

        for (a = 0; (a < count) && (resolution_count < MAX_LIST_ENTRIES); a++)
        {
            resolution_list[resolution_count].w = resolutions[i].w;
            resolution_list[resolution_count].h = resolutions[i].h;
            resolution_list[resolution_count].refresh = rates[a];
            resolution_count++;
        }
    }
}

static void resolution_text(wchar_t *text, int size, int w, int h, int refresh)
{
    if (refresh > 0)
    {
        swprintf(text, size, L"%d x %d @ %d Hz", w, h, refresh);
    }
    else
    {
        swprintf(text, size, L"%d x %d", w, h);
    }
}

/* the desktop's refresh rate, 0 if unknown */
static int desktop_refresh(void)
{
    DEVMODEW mode;

    memset(&mode, 0, sizeof(mode));
    mode.dmSize = sizeof(mode);

    return EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &mode) ? (int)mode.dmDisplayFrequency : 0;
}

/* the Display list, in its order */
static const int display_order[] = { DISPLAY_FULLSCREEN, DISPLAY_WINDOWED, DISPLAY_BORDERLESS };

static const int aa_values[] = { 0, 2, 4, 8 };
static const int fps_values[] = { 30, 60 };

static PortSettings settings;
static char ini_path[MAX_PATH];
static HFONT ui_font;
static int dpi = 96;
static HWND main_window;

#define S(v) MulDiv((v), dpi, 96)

static HWND control(HWND parent, const wchar_t *cls, const wchar_t *text, DWORD style, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, S(x), S(y), S(w), S(h),
        parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);

    SendMessageW(c, WM_SETFONT, (WPARAM)ui_font, TRUE);

    return c;
}

static HWND label(HWND parent, const wchar_t *text, int x, int y, int w)
{
    return control(parent, L"STATIC", text, SS_CENTERIMAGE | SS_NOTIFY, x, y, w, 24, 0);
}

static HWND combo(HWND parent, int x, int y, int w, int id)
{
    return control(parent, WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 320, id);
}

static void combo_add(int id, const wchar_t *text)
{
    SendDlgItemMessageW(main_window, id, CB_ADDSTRING, 0, (LPARAM)text);
}

static void combo_set(int id, int index)
{
    SendDlgItemMessageW(main_window, id, CB_SETCURSEL, index, 0);
}

static int combo_get(int id)
{
    return (int)SendDlgItemMessageW(main_window, id, CB_GETCURSEL, 0, 0);
}

/* a Yes/No pair of check squares */
static void yes_no(HWND parent, int x, int y, int idYes)
{
    control(parent, L"BUTTON", L"Yes", BS_CHECKBOX | WS_TABSTOP, x, y, 56, 24, idYes);
    control(parent, L"BUTTON", L"No", BS_CHECKBOX | WS_TABSTOP, x + 64, y, 56, 24, idYes + 1);
}

static void yes_no_set(int idYes, int value)
{
    CheckDlgButton(main_window, idYes, value ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(main_window, idYes + 1, value ? BST_UNCHECKED : BST_CHECKED);
}

static int yes_no_get(int idYes)
{
    return IsDlgButtonChecked(main_window, idYes) == BST_CHECKED;
}

/* a hover tooltip for one control */
static void tooltip(HWND parent, HWND target, const wchar_t *text)
{
    static HWND tip;
    TOOLINFOW ti;

    if (tip == NULL)
    {
        tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, parent, NULL, GetModuleHandleW(NULL), NULL);
        SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, S(300));
        SendMessageW(tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 30000);
    }

    memset(&ti, 0, sizeof(ti));
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    ti.hwnd = parent;
    ti.uId = (UINT_PTR)target;
    ti.lpszText = (wchar_t *)text;
    SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
}

/* the same tooltip on an option's label and its control(s) (0: none) */
static void option_tip(HWND parent, HWND lbl, int id1, int id2, const wchar_t *text)
{
    tooltip(parent, lbl, text);

    if (id1 != 0)
    {
        tooltip(parent, GetDlgItem(parent, id1), text);
    }

    if (id2 != 0)
    {
        tooltip(parent, GetDlgItem(parent, id2), text);
    }
}

/* a label and a list, or a label and a Yes/No pair, on one row with a tooltip */
static void combo_row(HWND parent, const wchar_t *text, int x, int y, int lw, int cx, int cw, int id, const wchar_t *tip)
{
    HWND lbl = label(parent, text, x, y, lw);

    combo(parent, cx, y, cw, id);
    option_tip(parent, lbl, id, 0, tip);
}

static HWND yes_no_row(HWND parent, const wchar_t *text, int x, int y, int lw, int cx, int idYes, const wchar_t *tip)
{
    HWND lbl = label(parent, text, x, y, lw);

    yes_no(parent, cx, y, idYes);
    option_tip(parent, lbl, idYes, idYes + 1, tip);

    return lbl;
}

/* the width, in 96-dpi units, the Area list needs for its longest name */
static int area_list_width(HWND parent)
{
    HDC dc = GetDC(parent);
    HFONT old = (HFONT)SelectObject(dc, ui_font);
    int widest = 0;
    int i;

    for (i = -1; i < COUNT(launcher_areas); i++)
    {
        wchar_t text[64];
        SIZE size;

        if (i < 0)
        {
            wcscpy(text, L"Default (from the disc)");
        }
        else
        {
            MultiByteToWideChar(CP_UTF8, 0, launcher_areas[i].label, -1, text, 64);
        }

        GetTextExtentPoint32W(dc, text, (int)wcslen(text), &size);

        if (size.cx > widest)
        {
            widest = size.cx;
        }
    }

    SelectObject(dc, old);
    ReleaseDC(parent, dc);

    /* the text, the arrow button and the borders */
    return MulDiv(widest + GetSystemMetrics(SM_CXVSCROLL), 96, dpi) + 14;
}

/* Game Movies: one of DC, PC, PSX (MOVIES_*) */
static void movies_set(int which)
{
    CheckDlgButton(main_window, ID_MOV_DC, (which == MOVIES_DC) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(main_window, ID_MOV_PC, (which == MOVIES_PC) ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(main_window, ID_MOV_PSX, (which == MOVIES_PSX) ? BST_CHECKED : BST_UNCHECKED);
}

static int movies_get(void)
{
    if (IsDlgButtonChecked(main_window, ID_MOV_DC) == BST_CHECKED) return MOVIES_DC;
    if (IsDlgButtonChecked(main_window, ID_MOV_PC) == BST_CHECKED) return MOVIES_PC;
    return MOVIES_PSX;
}

static void build_ui(HWND hwnd)
{
    HWND lbl;
    int y;
    int i;

    /* top right: the version */
    control(hwnd, L"STATIC", L"Version " REWRAITHED_VERSION, SS_RIGHT | WS_DISABLED, 440, 4, 200, 16, 0);

    /* --- left: video --- */
    control(hwnd, L"BUTTON", L"Video", BS_GROUPBOX, 12, 18, 300, 470, 0);

    y = 42;
    combo_row(hwnd, L"Display", 24, y, 96, 124, 176, ID_DISPLAY,
        L"Fullscreen takes over the screen at the chosen resolution. Windowed opens a window of that size. "
        L"Borderless covers the screen with a window, which is quicker to switch away from.");
    y += 36;
    combo_row(hwnd, L"Resolution", 24, y, 96, 124, 176, ID_RESOLUTION,
        L"The size the game is drawn at, in pixels: the screen mode in fullscreen, or the size of the window. "
        L"Each size the monitor offers is listed once per refresh rate it has at that size; the rate is used in fullscreen. "
        L"Windowed and borderless keep the desktop's own rate.");
    y += 36;
    combo_row(hwnd, L"Scaling", 24, y, 96, 124, 176, ID_SCALING,
        L"How movies and 2D screens are enlarged to the window. Nearest keeps their pixels sharp, Bilinear smooths them.");
    y += 36;
    combo_row(hwnd, L"Renderer", 24, y, 96, 124, 176, ID_RENDERER,
        L"The graphics API the game draws with. OpenGL 3.3 is the only one for now.");
    y += 36;
    yes_no_row(hwnd, L"VSync", 24, y, 96, 124, ID_VSYNC_YES,
        L"Waits for the monitor to finish each refresh before showing a new frame, which stops tearing.");
    y += 36;
    yes_no_row(hwnd, L"Pillarboxing", 24, y, 96, 124, ID_PILLAR_YES,
        L"Keeps the game's original 4:3 shape on wide screens, with black bars at the sides. "
        L"With No, the picture is stretched to fill the window.");
    y += 36;
    combo_row(hwnd, L"Filtering", 24, y, 96, 124, 176, ID_FILTERING,
        L"How 3D textures are drawn. Off keeps the sharp pixels of the PlayStation, Bilinear smooths them.");
    y += 36;
    yes_no_row(hwnd, L"Use PGXP", 24, y, 96, 124, ID_PGXP_YES,
        L"EXPERIMENTAL: may cause visual artifacts. "
        L"Places 3D geometry with sub-pixel precision instead of snapping it to whole PlayStation pixels, "
        L"which reduces the wobbling of polygons as they move.");
    y += 36;
    combo_row(hwnd, L"Antialiasing", 24, y, 96, 124, 176, ID_AA,
        L"Smooths the jagged edges of polygons. Higher values look smoother but need a faster graphics card.");
    y += 36;
    combo_row(hwnd, L"FPS Limit", 24, y, 96, 124, 176, ID_FPS,
        L"How many frames a second the game runs at. 30 is the original rate of the game, 60 is smoother.");

    /* the last rows of the box, just above Load Earlier Areas */
    combo_row(hwnd, L"Game Version", 24, 408, 96, 124, 176, ID_GAME_VERSION,
        L"Which game Play starts. Retail: the game as released in the US, from its disc image in the disc folder "
        L"next to the game. July 14: the prototype of July 14, 1999, once Load Earlier Areas has unpacked its "
        L"archive from the proto folder.");

    lbl = label(hwnd, L"Level Editor", 24, 444, 96);
    control(hwnd, L"BUTTON", L"Open Rewraithed Editor", BS_PUSHBUTTON | WS_TABSTOP, 124, 444, 176, 26, ID_EDITOR);
    option_tip(hwnd, lbl, ID_EDITOR, 0,
        L"Opens Rewraithed Editor, the level editor (built on Blender), to edit the game's areas and play them. "
        L"It is a download of its own: unzip it into the game's folder.");

    /* --- right: game --- */
    control(hwnd, L"BUTTON", L"Game", BS_GROUPBOX, 324, 18, 316, 470, 0);

    y = 42;
    combo_row(hwnd, L"Skip Intros", 336, y, 144, 484, 144, ID_SKIP,
        L"Skip to Menu leaves out the logos and goes to the main menu. "
        L"Skip to Game also leaves out the menu and starts the game right away.");
    y += 36;
    combo_row(hwnd, L"Dithering", 336, y, 144, 484, 144, ID_DITHER,
        L"The PlayStation's dot pattern that hides color banding. Off gives smoother colors, On looks like the original.");
    y += 36;
    combo_row(hwnd, L"Blend Distances", 336, y, 144, 484, 144, ID_BLEND,
        L"How the far edge of the fog meets the background. PSX Blend draws the colours next to the fog's as the "
        L"fog, as the PlayStation's screen shows them, so a doorway in the distance doesn't show as a faint flat shape. "
        L"Original leaves them as the game draws them. In game, F10 switches between them.");
    y += 36;
#ifdef NDEBUG
    /* the debug menu crashes the Release build: Debug builds only */
    yes_no_row(hwnd, L"Enable Debug Menu", 336, y, 144, 484, ID_DEBUG_YES,
        L"Only available in the Debug build: the debug menu crashes this one. To use it, download the Debug build "
        L"(the _debug-win32 zip of the release).");
    EnableWindow(GetDlgItem(hwnd, ID_DEBUG_YES), FALSE);
    EnableWindow(GetDlgItem(hwnd, ID_DEBUG_NO), FALSE);
#else
    yes_no_row(hwnd, L"Enable Debug Menu", 336, y, 144, 484, ID_DEBUG_YES,
        L"Opens the game's debug menu. In game, press Backspace, or Attack and Feed at the same time. "
        L"Retail had its menu emptied: it gets July 14's.");
#endif
    y += 36;
    yes_no_row(hwnd, L"Enable Logging", 336, y, 144, 484, ID_LOG_YES,
        L"Writes what the game does to rewraithed.log next to the game, including the details of a crash, "
        L"and how textures are placed in video memory to vram.log. Useful when reporting problems.");
    y += 36;
    yes_no_row(hwnd, L"Disable Cutscene Bars", 336, y, 144, 484, ID_NOLB_YES,
        L"Leaves out the black bars at the top and bottom of the screen during cutscenes, "
        L"so they fill the picture.");
    y += 36;
    yes_no_row(hwnd, L"Discord Rich Presence", 336, y, 144, 484, ID_DISCORD_YES,
        L"Shows on your Discord profile that you are playing Rewraithed, with the area you are in and the realm. "
        L"Needs the Discord app running on this PC.");
    y += 36;
    lbl = label(hwnd, L"Game Movies", 336, y, 144);
    control(hwnd, L"BUTTON", L"DC", BS_CHECKBOX | WS_TABSTOP, 484, y, 46, 24, ID_MOV_DC);
    control(hwnd, L"BUTTON", L"PC", BS_CHECKBOX | WS_TABSTOP, 534, y, 46, 24, ID_MOV_PC);
    control(hwnd, L"BUTTON", L"PSX", BS_CHECKBOX | WS_TABSTOP, 584, y, 52, 24, ID_MOV_PSX);
    tooltip(hwnd, lbl,
        L"Whose movies play. DC: the Dreamcast version's, the smoothest and sharpest (30 frames a second), from your "
        L"Dreamcast disc dump in the dreamcast folder. PC: the 1999 PC version's, from the .rpl files of its disc "
        L"(or an image of it) in the movies folder. PSX: the PlayStation's own.");
    y += 36;
    yes_no_row(hwnd, L"Use DC Models", 336, y, 144, 484, ID_DC_YES,
        L"EXPERIMENTAL: may cause visual artifacts or change how the game plays. "
        L"Draws Raziel and Kain with their more detailed models from the Dreamcast version. "
        L"Needs your own dump of the Dreamcast disc (the .gdi file and its track files) "
        L"in the dreamcast folder next to the game.");
    y += 36;
    yes_no_row(hwnd, L"Use Proto Assets", 336, y, 144, 484, ID_PROTO_YES,
        L"Uses assets from the April 14, 1999 prototype that the July build lacks: the Spirit Glyph's own icon "
        L"(with -uncut). Needs your own image of that prototype's disc in the proto folder next to the game, "
        L"or in a folder inside it (as Load Earlier Areas leaves it).");

    /* the last rows of the box, just above QoLs and the buttons */
    y = 408;
    lbl = label(hwnd, L"Controls", 336, y, 60);
    control(hwnd, L"BUTTON", L"Keyboard and Mouse", BS_PUSHBUTTON | WS_TABSTOP, 404, y, 128, 26, ID_CONTROLS);
    control(hwnd, L"BUTTON", L"Joystick", BS_PUSHBUTTON | WS_TABSTOP, 540, y, 88, 26, ID_JOYSTICK);
    tooltip(hwnd, GetDlgItem(hwnd, ID_JOYSTICK), L"Turn the joystick (a game controller) on or off, and choose its button for each action. The left stick also moves.");
    option_tip(hwnd, lbl, ID_CONTROLS, 0, L"Change the keys for each action, with an alternate key for each (the arrow keys also move), and the mouse buttons for attacking, telekinesis and aiming.");
    y += 36;
    lbl = label(hwnd, L"Achievements", 336, y, 82);
    control(hwnd, L"BUTTON", L"Log-in to RetroAchievements", BS_PUSHBUTTON | WS_TABSTOP, 422, y, 206, 26, ID_ACHIEVEMENTS);
    option_tip(hwnd, lbl, ID_ACHIEVEMENTS, 0, L"Sign in to RetroAchievements and earn the US release's achievements (casual mode). "
        L"They are off with the July 14 prototype, Earlier Areas or Lost Levels, an Area to start in, any Parameters, "
        L"the debug menu, and once a cheat code is entered.");
    control(hwnd, L"BUTTON", L"QoLs", BS_PUSHBUTTON | WS_TABSTOP, 488, 496, 64, 26, ID_QOLS);
    tooltip(hwnd, GetDlgItem(hwnd, ID_QOLS), L"Quality-of-life options, such as keeping the enemies of the block puzzles from coming back.");
    control(hwnd, L"BUTTON", L"Mods", BS_PUSHBUTTON | WS_TABSTOP, 560, 496, 80, 26, ID_MODS);
    tooltip(hwnd, GetDlgItem(hwnd, ID_MODS), L"Optional changes to the game, such as playing the intro movie from Soul Reaver 2.");

    /* the prototypes' maps, for the Area list */
    control(hwnd, L"BUTTON", L"Load Earlier Areas", BS_PUSHBUTTON | WS_TABSTOP, 24, 496, 140, 26, ID_LOAD_EARLIER);
    tooltip(hwnd, GetDlgItem(hwnd, ID_LOAD_EARLIER),
        L"Choose a prototype and one of its maps to start in, as with Area. Its maps then stand in for the game's "
        L"own wherever you go. The prototypes you put in the proto folder next to the game (their .7z or .zip "
        L"archives, with the date in their names) are unpacked and their maps copied out first.");
    control(hwnd, L"BUTTON", L"Load Lost Levels", BS_PUSHBUTTON | WS_TABSTOP, 170, 496, 130, 26, ID_LOAD_LOST);
    tooltip(hwnd, GetDlgItem(hwnd, ID_LOAD_LOST),
        L"Choose one of the Lost Levels to start in: the areas cut from the game that Soul Reaver 1 & 2 Remastered "
        L"brings back (the Undercity, the Smokestack, Kain's Retreat and the Forges). They are converted from "
        L"your Steam installation of the Remaster the first time.");

    /* --- bottom: the Area list as wide as its longest name, then Parameters
     * up to the buttons --- */
    {
        int areaWidth = area_list_width(hwnd);
        int paramsX = 64 + areaWidth + 12;

        combo_row(hwnd, L"Area", 24, 529, 36, 64, areaWidth, ID_AREA,
            L"Starts the game straight in the chosen area. Default starts where the disc does.");

        control(hwnd, L"BUTTON", L"Focus Game Window", BS_AUTOCHECKBOX | WS_TABSTOP, paramsX + 66, 498, 140, 22, ID_FOCUS);
        tooltip(hwnd, GetDlgItem(hwnd, ID_FOCUS),
            L"In fullscreen, the game keeps the screen to itself: it pauses when another window takes the focus.");

        lbl = label(hwnd, L"Parameters", paramsX, 529, 64);
        control(hwnd, L"EDIT", L"", ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, paramsX + 66, 530, 480 - (paramsX + 66), 22, ID_PARAMS);
        SendDlgItemMessageW(hwnd, ID_PARAMS, EM_SETLIMITTEXT, sizeof(settings.parameters) - 1, 0);
        option_tip(hwnd, lbl, ID_PARAMS, 0,
            L"Extra options for the game, as on its command line, separated by spaces. For example: "
            L"-uncut restores content cut from the game (Retail only), -material starts in the material realm, "
            L"-skipcutscene skips the cutscenes.");
    }

    /* no Exit button: the window's close button does that; no Save button:
     * each change is saved (main_proc) */
    control(hwnd, L"BUTTON", L"Play", BS_DEFPUSHBUTTON | WS_TABSTOP, 488, 526, 64, 30, ID_PLAY);
    control(hwnd, L"BUTTON", L"Update", BS_PUSHBUTTON | WS_TABSTOP, 560, 526, 80, 30, ID_UPDATE);
    tooltip(hwnd, GetDlgItem(hwnd, ID_UPDATE),
        L"Looks on GitHub for a newer version of Rewraithed, then downloads and installs it if you agree. "
        L"It reads \"Update!\" when one is out.");

    /* --- lists --- */
    for (i = 0; i < COUNT(display_order); i++)
    {
        static const wchar_t *const names[] = { L"Windowed", L"Fullscreen", L"Borderless" };

        combo_add(ID_DISPLAY, names[display_order[i]]);
    }

    build_resolution_list();

    for (i = 0; i < resolution_count; i++)
    {
        wchar_t text[48];

        resolution_text(text, 48, resolution_list[i].w, resolution_list[i].h, resolution_list[i].refresh);
        combo_add(ID_RESOLUTION, text);
    }

    combo_add(ID_SCALING, L"Nearest");
    combo_add(ID_SCALING, L"Bilinear");

    combo_add(ID_RENDERER, L"OpenGL 3.3");

    combo_add(ID_FILTERING, L"Off");
    combo_add(ID_FILTERING, L"Bilinear");

    combo_add(ID_AA, L"Off");
    combo_add(ID_AA, L"2x");
    combo_add(ID_AA, L"4x");
    combo_add(ID_AA, L"8x");

    combo_add(ID_AREA, L"Default (from the disc)");

    for (i = 0; i < COUNT(launcher_areas); i++)
    {
        wchar_t text[64];

        MultiByteToWideChar(CP_UTF8, 0, launcher_areas[i].label, -1, text, 64);
        combo_add(ID_AREA, text);
    }

    combo_add(ID_SKIP, L"Don't Skip");
    combo_add(ID_SKIP, L"Skip to Menu");
    combo_add(ID_SKIP, L"Skip to Game");

    combo_add(ID_DITHER, L"Off");
    combo_add(ID_DITHER, L"On");

    /* in GAME_* order */
    combo_add(ID_GAME_VERSION, L"Retail");
    combo_add(ID_GAME_VERSION, L"July 14");

    /* in BLEND_* order */
    combo_add(ID_BLEND, L"Original");
    combo_add(ID_BLEND, L"PSX Blend");
    combo_add(ID_FPS, L"30");
    combo_add(ID_FPS, L"60");
}

/* the Area list's entry after the game's areas: the map chosen with Load
 * Earlier Areas, if one is */
static void area_earlier_item(void)
{
    int count = (int)SendDlgItemMessageW(main_window, ID_AREA, CB_GETCOUNT, 0, 0);

    if (count > COUNT(launcher_areas) + 1)
    {
        SendDlgItemMessageW(main_window, ID_AREA, CB_DELETESTRING, COUNT(launcher_areas) + 1, 0);
    }

    if (settings.earlierAreas[0] != '\0')
    {
        wchar_t date[32];
        wchar_t text[64];

        const LostLevel *lost = lost_level_by_unit(settings.area);

        earlier_date_text(settings.earlierAreas, date, 32);

        if ((strcmp(settings.earlierAreas, "lost") == 0) && (lost != NULL))
        {
            _snwprintf(text, 64, L"%s: %hs", date, lost->name);
        }
        else
        {
            _snwprintf(text, 64, L"%s: %hs", date, settings.area);
        }

        text[63] = L'\0';
        combo_add(ID_AREA, text);
    }
}

static void show_settings(void)
{
    int i;
    int sel;

    for (i = 0; i < COUNT(display_order); i++)
    {
        if (display_order[i] == settings.display)
        {
            combo_set(ID_DISPLAY, i);
        }
    }


    sel = -1;

    {
        /* the saved size and rate; with no rate saved (older settings), the
         * size at the desktop's rate, else at its first (highest) rate */
        int wanted = (settings.refresh > 0) ? settings.refresh : desktop_refresh();
        int first = -1;

        for (i = 0; i < resolution_count; i++)
        {
            if ((resolution_list[i].w != settings.width) || (resolution_list[i].h != settings.height))
            {
                continue;
            }

            if (first < 0)
            {
                first = i;
            }

            if ((resolution_list[i].refresh == wanted) || (resolution_list[i].refresh == 0))
            {
                sel = i;
                break;
            }
        }

        if ((sel < 0) && (settings.refresh == 0))
        {
            sel = first;
        }
    }

    if (sel < 0)
    {
        /* a size or rate from the file that is not in the list */
        wchar_t text[48];

        resolution_text(text, 48, settings.width, settings.height, settings.refresh);
        sel = (int)SendDlgItemMessageW(main_window, ID_RESOLUTION, CB_ADDSTRING, 0, (LPARAM)text);
    }

    combo_set(ID_RESOLUTION, sel);
    combo_set(ID_SCALING, settings.scaleLinear ? 1 : 0);
    combo_set(ID_RENDERER, 0);
    yes_no_set(ID_VSYNC_YES, settings.vsync);
    yes_no_set(ID_PILLAR_YES, settings.pillarbox);
    yes_no_set(ID_NOLB_YES, settings.noLetterbox);
    SendDlgItemMessageW(main_window, ID_FOCUS, BM_SETCHECK, settings.focusWindow ? BST_CHECKED : BST_UNCHECKED, 0);
    combo_set(ID_FILTERING, settings.filtering ? 1 : 0);
    yes_no_set(ID_PGXP_YES, settings.pgxp);

    for (i = 0; i < COUNT(aa_values); i++)
    {
        if (aa_values[i] == settings.antialiasing)
        {
            combo_set(ID_AA, i);
        }
    }

    sel = 0;
    area_earlier_item();

    for (i = 0; i < COUNT(launcher_areas); i++)
    {
        if (_stricmp(launcher_areas[i].unit, settings.area) == 0)
        {
            sel = i + 1;
            break;
        }
    }

    if (settings.earlierAreas[0] != '\0')
    {
        sel = COUNT(launcher_areas) + 1;
    }

    combo_set(ID_AREA, sel);
    combo_set(ID_SKIP, settings.skipIntros);
    combo_set(ID_DITHER, settings.dithering ? 1 : 0);
    combo_set(ID_BLEND, settings.blendDistances);
    combo_set(ID_GAME_VERSION, settings.gameVersion);
#ifdef NDEBUG
    yes_no_set(ID_DEBUG_YES, 0);                /* Debug builds only */
#else
    yes_no_set(ID_DEBUG_YES, settings.debugMenu);
#endif
    yes_no_set(ID_LOG_YES, settings.logging);
    yes_no_set(ID_DISCORD_YES, settings.discordPresence);

    /* only on while the Dreamcast disc is in the dreamcast folder */
    yes_no_set(ID_DC_YES, settings.dcModels && dc_disc_locate(NULL, 0, NULL, 0));

    /* only on while the April disc is in the proto folder */
    yes_no_set(ID_PROTO_YES, settings.protoAssets && proto_disc_locate(PROTO_DISC_APRIL, NULL, 0, NULL, 0));
    {
        int movies = settings.gameMovies;

        if (((movies == MOVIES_DC) && !dc_disc_locate(NULL, 0, NULL, 0)) || ((movies == MOVIES_PC) && !pc_disc_locate(NULL, 0)))
        {
            movies = MOVIES_PSX;
        }

        movies_set(movies);
    }

    {
        wchar_t params[256];

        MultiByteToWideChar(CP_UTF8, 0, settings.parameters, -1, params, 256);
        SetDlgItemTextW(main_window, ID_PARAMS, params);
    }

    /* 30 or 60: higher limits and unlimited, from older versions, run at 60 */
    sel = ((settings.fpsLimit > 30) || (settings.fpsLimit <= 0)) ? 1 : 0;

    combo_set(ID_FPS, sel);
}

static void read_settings(void)
{
    int sel;
    wchar_t text[48];

    settings.display = display_order[combo_get(ID_DISPLAY)];

    sel = combo_get(ID_RESOLUTION);
    SendDlgItemMessageW(main_window, ID_RESOLUTION, CB_GETLBTEXT, sel, (LPARAM)text);
    settings.refresh = 0;

    if (swscanf(text, L"%d x %d @ %d", &settings.width, &settings.height, &settings.refresh) < 3)
    {
        settings.refresh = 0;
    }

    settings.scaleLinear = combo_get(ID_SCALING) == 1;
    settings.vsync = yes_no_get(ID_VSYNC_YES);
    settings.pillarbox = yes_no_get(ID_PILLAR_YES);
    settings.noLetterbox = yes_no_get(ID_NOLB_YES);
    settings.focusWindow = (SendDlgItemMessageW(main_window, ID_FOCUS, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings.filtering = combo_get(ID_FILTERING) == 1;
    settings.pgxp = yes_no_get(ID_PGXP_YES);
    settings.antialiasing = aa_values[combo_get(ID_AA)];

    sel = combo_get(ID_AREA);

    /* the earlier area stays until another is chosen */
    if ((sel <= COUNT(launcher_areas)) || (settings.earlierAreas[0] == '\0'))
    {
        snprintf(settings.area, sizeof(settings.area), "%s", (sel > 0) ? launcher_areas[sel - 1].unit : "");

        if (settings.earlierAreas[0] != '\0')
        {
            settings.earlierAreas[0] = '\0';
            area_earlier_item();
        }
    }

    settings.skipIntros = combo_get(ID_SKIP);
    settings.dithering = combo_get(ID_DITHER) == 1;
    settings.blendDistances = combo_get(ID_BLEND);
    settings.gameVersion = (combo_get(ID_GAME_VERSION) == GAME_JULY14) ? GAME_JULY14 : GAME_RETAIL;
    settings.preloadChunks = 0;
#ifndef NDEBUG
    settings.debugMenu = yes_no_get(ID_DEBUG_YES);  /* a Release launcher keeps it as saved */
#endif
    settings.logging = yes_no_get(ID_LOG_YES);
    settings.discordPresence = yes_no_get(ID_DISCORD_YES);
    settings.dcModels = yes_no_get(ID_DC_YES);
    settings.protoAssets = yes_no_get(ID_PROTO_YES);
    settings.gameMovies = movies_get();
    settings.fpsLimit = fps_values[combo_get(ID_FPS)];

    {
        wchar_t params[256];

        GetDlgItemTextW(main_window, ID_PARAMS, params, 256);
        WideCharToMultiByte(CP_UTF8, 0, params, -1, settings.parameters, sizeof(settings.parameters), NULL, NULL);
    }
}

static int save(void)
{
    read_settings();

    if (!port_settings_save(&settings, ini_path))
    {
        MessageBoxW(main_window, L"Could not write rewraithed.ini next to the launcher.", L"Rewraithed", MB_ICONERROR);
        return 0;
    }

    return 1;
}

typedef struct
{
    DWORD pid;
    HWND found;
} GameWindowSearch;

static BOOL CALLBACK find_game_window(HWND hwnd, LPARAM lp)
{
    GameWindowSearch *search = (GameWindowSearch *)lp;
    DWORD pid = 0;

    GetWindowThreadProcessId(hwnd, &pid);

    if ((pid == search->pid) && IsWindowVisible(hwnd) && (GetWindow(hwnd, GW_OWNER) == NULL))
    {
        search->found = hwnd;
        return FALSE;
    }

    return TRUE;
}

/* Waits (up to 10 s, or until the game ends) for the game's window to
 * show, then puts it in front with the keyboard, while the launcher is
 * still the window in front and so may. */
static void focus_game_window(const PROCESS_INFORMATION *pi)
{
    GameWindowSearch search;
    DWORD start = GetTickCount();

    search.pid = pi->dwProcessId;
    search.found = NULL;

    while ((GetTickCount() - start) < 10000)
    {
        MSG msg;

        if (WaitForSingleObject(pi->hProcess, 0) == WAIT_OBJECT_0)
        {
            return;
        }

        EnumWindows(find_game_window, (LPARAM)&search);

        if (search.found != NULL)
        {
            SetForegroundWindow(search.found);
            return;
        }

        /* the launcher's window still answers (painting) meanwhile */
        while (PeekMessageW(&msg, NULL, WM_PAINT, WM_PAINT, PM_REMOVE))
        {
            DispatchMessageW(&msg);
        }

        Sleep(50);
    }
}

/* the game the Game Version list picks (cmake/Game.cmake builds both) */
static const wchar_t *game_exe_name(void)
{
    return (settings.gameVersion == GAME_RETAIL) ? L"rewraithed.exe" : L"rewraithed-jly14.exe";
}

/* Level Editor: rewraithed-editor.exe next to the launcher starts it (and
 * says so if the editor's folder isn't there) */
static void open_editor(void)
{
    wchar_t exe[MAX_PATH];
    wchar_t dir[MAX_PATH];
    wchar_t *slash;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;

    GetModuleFileNameW(NULL, dir, MAX_PATH);
    slash = wcsrchr(dir, L'\\');

    if (slash != NULL)
    {
        *slash = L'\0';
    }

    swprintf(exe, MAX_PATH, L"%s\\rewraithed-editor.exe", dir);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);

    if (!CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi))
    {
        MessageBoxW(main_window, L"Rewraithed Editor isn't installed. It is a download of its own: unzip it into the "
            L"game's folder, so that rewraithed-editor.exe and its editor folder sit next to the launcher.",
            L"Level Editor", MB_ICONINFORMATION);
        return;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}

/* That prototype's disc is in the proto folder: 1. Otherwise the folder is
 * made and a message box (`title`) tells where the disc goes. */
static int proto_disc_found(HWND hwnd, ProtoDisc disc, const wchar_t *title)
{
    char problem[700];
    char folder[MAX_PATH];
    wchar_t text[2000];
    HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
    int found = proto_disc_locate(disc, NULL, 0, problem, sizeof(problem));

    SetCursor(old);

    if (found)
    {
        return 1;
    }

    proto_disc_folder(folder, sizeof(folder));
    CreateDirectoryA(folder, NULL);

    swprintf(text, 2000,
        L"%ls needs your own copy of the %hs prototype of Soul Reaver.\n\n"
        L"Place your image of its disc (the .cue and .bin, or the .bin alone) in this folder, or in a folder "
        L"inside it:\n\n%hs\n\n"
        L"or place the prototype's archive (.7z or .zip, with its date in the name) there and press "
        L"Load Earlier Areas, which unpacks it into a folder named by its date. Then try again.\n\n(%hs)",
        title, proto_disc_name(disc), folder, problem);
    MessageBoxW(hwnd, text, title, MB_ICONINFORMATION);
    return 0;
}

/* the Parameters box names `flag` (as a whole word) */
static int parameter_given(const char *flag)
{
    const char *p = settings.parameters;
    size_t n = strlen(flag);

    while (*p != '\0')
    {
        while ((*p == ' ') || (*p == '\t'))
        {
            p++;
        }

        if ((_strnicmp(p, flag, n) == 0) && ((p[n] == '\0') || (p[n] == ' ') || (p[n] == '\t')))
        {
            return 1;
        }

        while ((*p != '\0') && (*p != ' ') && (*p != '\t'))
        {
            p++;
        }
    }

    return 0;
}

static int play(void)
{
    wchar_t exe[MAX_PATH];
    wchar_t dir[MAX_PATH];
    wchar_t *slash;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;

    if (!save())
    {
        return 0;
    }

    /* the experimental options: the player confirms */
    if (settings.pgxp || settings.dcModels)
    {
        wchar_t text[700];
        const wchar_t *which = (settings.pgxp && settings.dcModels) ? L"\"Use PGXP\" and \"Use DC Models\" are" :
            (settings.pgxp ? L"\"Use PGXP\" is" : L"\"Use DC Models\" is");
        int both = settings.pgxp && settings.dcModels;

        swprintf(text, 700,
            L"%s on.\n\n%s still EXPERIMENTAL: %s may cause visual artifacts or change how the game plays "
            L"in ways it shouldn't, and %s not recommended for a first run.\n\n"
            L"Do you want to play with %s on anyway?",
            which, both ? L"Both features are" : L"This feature is", both ? L"they" : L"it", both ? L"are" : L"is",
            both ? L"them" : L"it");

        if (MessageBoxW(main_window, text, L"Experimental Features", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
        {
            return 0;
        }
    }

    /* signed in to RetroAchievements, with something on that keeps the
     * achievements off (port/src/achievements.c): the player confirms */
    if (settings.achievements && (settings.raToken[0] != '\0'))
    {
        wchar_t text[900];
        wchar_t list[600] = L"";
        const char *p = settings.parameters;

        while ((*p == ' ') || (*p == '\t'))
        {
            p++;
        }

        if (settings.gameVersion == GAME_JULY14)
        {
            wcscat(list, L"\n\u2022 Game Version is the July 14 prototype");
        }

        if (_stricmp(settings.earlierAreas, "lost") == 0)
        {
            wcscat(list, L"\n\u2022 Lost Levels are loaded");
        }
        else if (settings.earlierAreas[0] != '\0')
        {
            wcscat(list, L"\n\u2022 Earlier Areas are loaded");
        }

        if (settings.area[0] != '\0')
        {
            wcscat(list, L"\n\u2022 an Area to start in is chosen");
        }

        if (*p != '\0')
        {
            wcscat(list, L"\n\u2022 Parameters are given");
        }

#ifndef NDEBUG
        /* a Release build has no debug menu, whatever the settings say */
        if (settings.debugMenu)
        {
            wcscat(list, L"\n\u2022 the debug menu is enabled");
        }
#endif

        if (list[0] != 0)
        {
            swprintf(text, 900,
                L"Achievements are on, but will stay off this session because:\n%s\n\n"
                L"Do you want to play without achievements?", list);

            if (MessageBoxW(main_window, text, L"RetroAchievements", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES)
            {
                return 0;
            }
        }
    }

    /* -uncut requires the retail game, both discs and the Lost Levels (port/src/pc_main.c) */
    if (parameter_given("-uncut") && (settings.gameVersion == GAME_JULY14))
    {
        MessageBoxW(main_window, L"-uncut needs the Retail version of the game. Choose Retail as Game Version, or remove "
            L"-uncut from Parameters.", L"-uncut", MB_ICONINFORMATION);
        return 0;
    }

    if (parameter_given("-uncut") &&
        (!proto_disc_found(main_window, PROTO_DISC_FEBRUARY, L"-uncut") ||
         !proto_disc_found(main_window, PROTO_DISC_APRIL, L"-uncut")))
    {
        return 0;
    }

    if (parameter_given("-uncut") && !lost_levels_ready())
    {
        if (MessageBoxW(main_window,
            L"-uncut needs the Lost Levels (the Undercity and other cut areas). They aren't loaded, or were loaded "
            L"with an older version of Rewraithed.\n\n"
            L"Load the Lost Levels now, then play? This takes a minute or two.",
            L"Lost Levels", MB_ICONWARNING | MB_YESNO) != IDYES)
        {
            return 0;
        }

        if (!lost_levels_convert(main_window, ui_font, dpi))
        {
            return 0;
        }
    }

    GetModuleFileNameW(NULL, dir, MAX_PATH);
    slash = wcsrchr(dir, L'\\');

    if (slash != NULL)
    {
        *slash = L'\0';
    }

    swprintf(exe, MAX_PATH, L"%s\\%s", dir, game_exe_name());

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);

    /* no console window: with logging on, output goes to rewraithed.log */
    if (!CreateProcessW(exe, NULL, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, dir, &si, &pi))
    {
        wchar_t text[200];

        swprintf(text, 200, L"Could not start %s. It must be in the same folder as the launcher.", game_exe_name());
        MessageBoxW(main_window, text, L"Rewraithed", MB_ICONERROR);
        return 0;
    }

    /* Windows lets a program take the foreground only if the one in front
     * allows it, and once the launcher closes the window behind it is in
     * front: so the launcher waits for the game's window and puts it in
     * front itself, with the keyboard (the game raises it too:
     * PsyX_PortRaiseWindow). */
    AllowSetForegroundWindow(pi.dwProcessId);
    focus_game_window(&pi);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    return 1;
}

/* set once the window shows the settings: until then, filling the controls
 * must not save */
static int ui_ready;

/* each change of an option is saved at once; a failure is told once */
static void autosave(void)
{
    static int warned;

    read_settings();

    if (!port_settings_save(&settings, ini_path) && !warned)
    {
        warned = 1;
        MessageBoxW(main_window, L"Could not write rewraithed.ini next to the launcher.", L"Rewraithed", MB_ICONERROR);
    }
}

static LRESULT CALLBACK main_proc_options(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

static LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT result;
    int id = LOWORD(wp);
    int code = HIWORD(wp);

    if (msg == WM_APP_UPDATE)
    {
        if (wp)
        {
            SetDlgItemTextW(hwnd, ID_UPDATE, L"Update!");
        }

        return 0;
    }

    if ((msg == WM_COMMAND) && (id == ID_UPDATE))
    {
        if (update_run(hwnd))
        {
            DestroyWindow(hwnd);
        }

        return 0;
    }

    result = main_proc_options(hwnd, msg, wp, lp);

    if ((msg == WM_COMMAND) && ui_ready && (id != ID_PLAY) && IsWindow(hwnd) &&
        ((code == BN_CLICKED) || (code == CBN_SELCHANGE) || ((id == ID_PARAMS) && (code == EN_CHANGE))))
    {
        autosave();
    }

    return result;
}

static LRESULT CALLBACK main_proc_options(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_COMMAND:
    {
        int id = LOWORD(wp);

        switch (id)
        {
        case ID_DC_YES:
        {
            char problem[700];
            char folder[MAX_PATH];
            wchar_t text[1200];

            if (!dc_disc_locate(NULL, 0, problem, sizeof(problem)))
            {
                dc_disc_folder(folder, sizeof(folder));
                CreateDirectoryA(folder, NULL);

                swprintf(text, 1200,
                    L"The Dreamcast models are read from your own copy of the Dreamcast version of Soul Reaver.\n\n"
                    L"Place your dump of the disc, the .gdi file with all its track files, in this folder:\n\n%hs\n\n"
                    L"then choose Yes again.\n\n(%hs)", folder, problem);
                MessageBoxW(hwnd, text, L"Use DC Models", MB_ICONINFORMATION);
                yes_no_set(ID_DC_YES, 0);
                return 0;
            }

            yes_no_set(ID_DC_YES, 1);
            return 0;
        }
        case ID_DC_NO:
            yes_no_set(ID_DC_YES, 0);
            return 0;
        case ID_PROTO_YES:
            yes_no_set(ID_PROTO_YES, proto_disc_found(hwnd, PROTO_DISC_APRIL, L"Use Proto Assets"));
            return 0;
        case ID_PROTO_NO:
            yes_no_set(ID_PROTO_YES, 0);
            return 0;
        case ID_MOV_DC:
        {
            char problem[700];
            char folder[MAX_PATH];
            wchar_t text[1200];

            if (!dc_disc_locate(NULL, 0, problem, sizeof(problem)))
            {
                dc_disc_folder(folder, sizeof(folder));
                CreateDirectoryA(folder, NULL);

                swprintf(text, 1200,
                    L"The Dreamcast movies are read from your own copy of the Dreamcast version of Soul Reaver.\n\n"
                    L"Place your dump of the disc, the .gdi file with all its track files, in this folder:\n\n%hs\n\n"
                    L"then choose DC again.\n\n(%hs)", folder, problem);
                MessageBoxW(hwnd, text, L"Game Movies", MB_ICONINFORMATION);
                return 0;
            }

            movies_set(MOVIES_DC);
            return 0;
        }
        case ID_MOV_PSX:
            movies_set(MOVIES_PSX);
            return 0;
        case ID_MOV_PC:
        {
            char problem[700];
            char folder[MAX_PATH];
            wchar_t text[1200];
            HCURSOR old = SetCursor(LoadCursor(NULL, IDC_WAIT));
            int found = pc_disc_locate(problem, sizeof(problem));

            SetCursor(old);

            if (!found)
            {
                pc_disc_folder(folder, sizeof(folder));
                CreateDirectoryA(folder, NULL);

                swprintf(text, 1200,
                    L"The PC movies are read from your own copy of the 1999 PC version of Soul Reaver.\n\n"
                    L"Place the .rpl files from the root of its disc, or an image of the disc (.iso), in this folder:\n\n%hs\n\n"
                    L"then choose PC again.\n\n(%hs)", folder, problem);
                MessageBoxW(hwnd, text, L"Game Movies", MB_ICONINFORMATION);
                return 0;
            }

            movies_set(MOVIES_PC);
            return 0;
        }
        case ID_VSYNC_YES: case ID_VSYNC_NO:
        case ID_PILLAR_YES: case ID_PILLAR_NO:
        case ID_PGXP_YES: case ID_PGXP_NO:
        case ID_DEBUG_YES: case ID_DEBUG_NO:
        case ID_LOG_YES: case ID_LOG_NO:
        case ID_DISCORD_YES: case ID_DISCORD_NO:
        {
            /* Yes ids are even offsets from ID_VSYNC_YES */
            int yesId = ((id - ID_VSYNC_YES) % 2 == 0) ? id : id - 1;

            if ((id >= ID_PRELOAD_YES) && (id <= ID_DISCORD_NO))
            {
                yesId = ((id - ID_PRELOAD_YES) % 2 == 0) ? id : id - 1;
            }

            yes_no_set(yesId, id == yesId);
            return 0;
        }
        case ID_NOLB_YES: case ID_NOLB_NO:
            yes_no_set(ID_NOLB_YES, id == ID_NOLB_YES);
            return 0;
        case ID_CONTROLS:
            controls_dialog(hwnd, &settings, ui_font, dpi);
            return 0;
        case ID_JOYSTICK:
            joystick_dialog(hwnd, &settings, ui_font, dpi);
            return 0;
        case ID_QOLS:
            qols_dialog(hwnd, &settings, ui_font, dpi);
            return 0;
        case ID_ACHIEVEMENTS:
            ra_dialog(hwnd, &settings, ui_font, dpi);
            return 0;
        case ID_MODS:
            mods_dialog(hwnd, &settings, ui_font, dpi);
            return 0;
        case ID_LOAD_LOST:
            if (lost_load_dialog(hwnd, &settings, ui_font, dpi))
            {
                area_earlier_item();
                combo_set(ID_AREA, COUNT(launcher_areas) + 1);
            }
            return 0;
        case ID_LOAD_EARLIER:
            if (earlier_load_dialog(hwnd, &settings, ui_font, dpi))
            {
                area_earlier_item();
                combo_set(ID_AREA, COUNT(launcher_areas) + 1);
            }
            return 0;
        case ID_EDITOR:
            open_editor();
            return 0;
        case ID_PLAY:
            if (play())
            {
                DestroyWindow(hwnd);
            }
            return 0;
        }

        break;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    WNDCLASSW wc;
    NONCLIENTMETRICSW ncm;
    RECT r;
    MSG msg;
    HDC screen;

    (void)prev;
    (void)cmd;

    SetProcessDPIAware();
    InitCommonControls();

    screen = GetDC(NULL);
    dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);

    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    ui_font = CreateFontIndirectW(&ncm.lfMessageFont);

    port_settings_defaults(&settings);
    port_settings_path(ini_path, sizeof(ini_path));
    port_settings_load(&settings, ini_path);

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = main_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(wc.hInstance, MAKEINTRESOURCE(1));   /* port/res/rewraithed.rc */
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"RewraithedLauncher";
    RegisterClassW(&wc);

    r.left = 0;
    r.top = 0;
    r.right = S(652);
    r.bottom = S(568);
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

    main_window = CreateWindowW(L"RewraithedLauncher", L"Rewraithed Launcher",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
        r.right - r.left, r.bottom - r.top, NULL, NULL, inst, NULL);

    build_ui(main_window);
    show_settings();
    ui_ready = 1;

    update_cleanup();
    update_check_async(main_window);

    ShowWindow(main_window, show);
    UpdateWindow(main_window);

    while (GetMessageW(&msg, NULL, 0, 0))
    {
        if (!IsDialogMessageW(main_window, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    return 0;
}
