/*
 * The port's additions to PsyCross's OpenGL renderer, called from hooks that
 * port/fixups.cmake puts into src/render/PsyX_render.cpp:
 *
 *  - the view rectangle: the 4:3 part of the window when pillarboxing,
 *    else the whole window (PsyCross stretches the PSX picture over it);
 *  - reading the frame back into VRAM from that rectangle, through a
 *    single-sampled copy when the window is multisampled (a multisampled
 *    framebuffer cannot be blitted with scaling);
 *  - the texture filter, which can be overridden per draw (2D pictures
 *    follow the "Scaling" setting, 3D follows "Filtering").
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include <SDL.h>

#include "psx/types.h"
#include "psx/libgte.h"
#include "psx/libgpu.h"

#include "PsyX/common/glad.h"
#include "PsyX/PsyX_globals.h"
#include "PsyX/PsyX_public.h"
#include "PsyX/PsyX_render.h"

#include "port/software.h"
#include "port/textures.h"

extern SDL_Window *g_window;   /* PsyX_render.cpp */
extern "C" DISPENV activeDispEnv;   /* PsyX_GPU.cpp */
void GR_CopyRGBAFramebufferToVRAM(unsigned int *src, int x, int y, int w, int h, int update_vram, int flip_y);
extern unsigned short vram[VRAM_WIDTH * VRAM_HEIGHT];   /* PsyX_render.cpp: VRAM as the CPU keeps it */

extern "C" {

/* The game's window brought to the front and given the keyboard, once it
 * is made: started from the launcher, it would otherwise open behind
 * whatever window had the focus (the launcher allows it to take the
 * foreground: port/launcher/launcher.c). */
void PsyX_PortRaiseWindow(void)
{
    if (g_window == NULL)
    {
        return;
    }

    SDL_ShowWindow(g_window);
    SDL_RaiseWindow(g_window);
}

/* Borderless fullscreen at the desktop's own resolution. */
void PsyX_PortSetBorderless(void)
{
    if (g_window == NULL)
    {
        return;
    }

    SDL_SetWindowFullscreen(g_window, SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_GetWindowSize(g_window, &g_windowWidth, &g_windowHeight);
}

/* A window of the chosen size, centred, from either fullscreen (Alt+Enter,
 * video_hotkeys.c). Leaving exclusive fullscreen gives the display its own
 * mode back. */
void PsyX_PortSetWindowed(int width, int height)
{
    if (g_window == NULL)
    {
        return;
    }

    SDL_SetWindowFullscreen(g_window, 0);
    SDL_SetWindowSize(g_window, width, height);
    SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_GetWindowSize(g_window, &g_windowWidth, &g_windowHeight);
}

/* Fullscreen at the display mode closest to the chosen size and refresh rate
 * (the launcher's Resolution list), from a window made windowed: the mode is
 * set before the window goes fullscreen, so the display changes mode once.
 * When that mode is not the desktop's, the display goes dark for a moment
 * while it resyncs; the game waits it out on a black picture, so that the
 * first logo is not shown to a dark screen. */
void PsyX_PortSetFullscreenMode(int width, int height, int refresh)
{
    SDL_DisplayMode want;
    SDL_DisplayMode got;
    SDL_DisplayMode desktop;
    int display;

    if (g_window == NULL)
    {
        return;
    }

    display = SDL_GetWindowDisplayIndex(g_window);

    memset(&want, 0, sizeof(want));
    want.w = width;
    want.h = height;
    want.refresh_rate = refresh;

    if ((display >= 0) && (SDL_GetClosestDisplayMode(display, &want, &got) != NULL))
    {
        SDL_SetWindowDisplayMode(g_window, &got);
    }
    else
    {
        printf("[rewraithed] no fullscreen mode near %dx%d @ %d Hz\n", width, height, refresh);
        got = want;
    }

    SDL_SetWindowFullscreen(g_window, SDL_WINDOW_FULLSCREEN);
    SDL_GetWindowSize(g_window, &g_windowWidth, &g_windowHeight);

    printf("[rewraithed] fullscreen mode %dx%d @ %d Hz\n", got.w, got.h, got.refresh_rate);

    if ((display >= 0) && (SDL_GetDesktopDisplayMode(display, &desktop) == 0) &&
        ((desktop.w != got.w) || (desktop.h != got.h) || ((got.refresh_rate != 0) && (desktop.refresh_rate != got.refresh_rate))))
    {
        Uint32 until = SDL_GetTicks() + 2000;

        while (SDL_GetTicks() < until)
        {
            SDL_Event event;

            while (SDL_PollEvent(&event))
            {
            }

            if (g_port_software)
            {
                port_software_black();
            }
            else
            {
                glViewport(0, 0, g_windowWidth, g_windowHeight);
                glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
                glClear(GL_COLOR_BUFFER_BIT);
                SDL_GL_SwapWindow(g_window);
            }

            SDL_Delay(10);
        }
    }
}

/* The window's SDL flags (minimized, input focus), 0 without a window. */
unsigned int PsyX_PortWindowFlags(void)
{
    return (g_window != NULL) ? (unsigned int)SDL_GetWindowFlags(g_window) : 0;
}

/* Refresh rate of the window's display, 0 if unknown. */
int PsyX_PortRefreshRate(void)
{
    SDL_DisplayMode mode;

    if ((g_window == NULL) || (SDL_GetWindowDisplayMode(g_window, &mode) != 0))
    {
        return 0;
    }

    return mode.refresh_rate;
}

/* Window title, e.g. to show the frame rate. */
void PsyX_PortSetTitle(const char *title)
{
    if (g_window != NULL)
    {
        SDL_SetWindowTitle(g_window, title);
    }
}

int g_cfg_dithering = 1;        /* GPU dithering of shaded polygons */
int g_cfg_pillarbox = 1;        /* keep the PSX 4:3 picture */
int g_port_force_filter = -1;   /* >= 0: overrides g_cfg_bilinearFiltering */

int g_portViewX, g_portViewY, g_portViewW, g_portViewH;

static void port_compute_view(void)
{
    int w = g_windowWidth;
    int h = g_windowHeight;

    g_portViewX = 0;
    g_portViewY = 0;
    g_portViewW = w;
    g_portViewH = h;

    if (!g_cfg_pillarbox || (w <= 0) || (h <= 0))
    {
        return;
    }

    if (w * 3 > h * 4)
    {
        /* wider than 4:3: bars left and right */
        g_portViewW = h * 4 / 3;
        g_portViewX = (w - g_portViewW) / 2;
    }
    else if (w * 3 < h * 4)
    {
        /* taller: bars above and below */
        g_portViewH = w * 3 / 4;
        g_portViewY = (h - g_portViewH) / 2;
    }
}

/* Replaces PsyCross's full-window viewport. Bars are cleared to black. */
void PsyX_PortSetView(void)
{
    port_compute_view();

    if ((g_portViewW != g_windowWidth) || (g_portViewH != g_windowHeight))
    {
        GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        GLint box[4];
        GLfloat clear[4];

        glGetIntegerv(GL_SCISSOR_BOX, box);
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);

        glEnable(GL_SCISSOR_TEST);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

        if (g_portViewX > 0)
        {
            glScissor(0, 0, g_portViewX, g_windowHeight);
            glClear(GL_COLOR_BUFFER_BIT);
            glScissor(g_portViewX + g_portViewW, 0, g_windowWidth - g_portViewX - g_portViewW, g_windowHeight);
            glClear(GL_COLOR_BUFFER_BIT);
        }

        if (g_portViewY > 0)
        {
            glScissor(0, 0, g_windowWidth, g_portViewY);
            glClear(GL_COLOR_BUFFER_BIT);
            glScissor(0, g_portViewY + g_portViewH, g_windowWidth, g_windowHeight - g_portViewY - g_portViewH);
            glClear(GL_COLOR_BUFFER_BIT);
        }

        glClearColor(clear[0], clear[1], clear[2], clear[3]);
        glScissor(box[0], box[1], box[2], box[3]);

        if (!scissor)
        {
            glDisable(GL_SCISSOR_TEST);
        }
    }

    glViewport(g_portViewX, g_portViewY, g_portViewW, g_portViewH);
}

/* Replaces PsyCross's clear (the game's background fill), which covered the
 * whole window and so painted the pillarbox bars in the area's fog colour.
 * In the window only the view rectangle is cleared. */
void PsyX_PortClear(void)
{
    GLint fbo = 0;

    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);

    if ((fbo == 0) && ((g_portViewW != g_windowWidth) || (g_portViewH != g_windowHeight)))
    {
        GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        GLint box[4];

        glGetIntegerv(GL_SCISSOR_BOX, box);
        glEnable(GL_SCISSOR_TEST);
        glScissor(g_portViewX, g_portViewY, g_portViewW, g_portViewH);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glScissor(box[0], box[1], box[2], box[3]);

        if (!scissor)
        {
            glDisable(GL_SCISSOR_TEST);
        }

        return;
    }

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

/* A scissor rectangle given in 0..1 of the PSX screen (top-down). */
void PsyX_PortScissor(float x, float y, float w, float h)
{
    const float flipOffset = (float)g_portViewH - h * (float)g_portViewH;

    glScissor((GLint)(g_portViewX + x * g_portViewW), (GLint)(g_portViewY + flipOffset - y * g_portViewH),
        (GLsizei)(w * g_portViewW), (GLsizei)(h * g_portViewH));
}

/* Copies the view rectangle of the window into the bound draw framebuffer
 * at (x, y, w, h), flipped (the readback into VRAM). */
void PsyX_PortBlitFromWindow(int x, int y, int w, int h)
{
    static GLuint resolveFbo;
    static GLuint resolveTex;
    static int resolveW, resolveH;
    GLint drawFbo = 0;
    GLint samples = 0;

    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    /* GL_SAMPLES describes the draw framebuffer: ask about the window */
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glGetIntegerv(GL_SAMPLES, &samples);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);

    if (samples <= 1)
    {
        glBlitFramebuffer(g_portViewX, g_portViewY, g_portViewX + g_portViewW, g_portViewY + g_portViewH,
            x, y + h, x + w, y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        return;
    }

    /* resolve the multisampled window at its own size first */
    if ((resolveFbo == 0) || (resolveW != g_windowWidth) || (resolveH != g_windowHeight))
    {
        if (resolveFbo == 0)
        {
            glGenFramebuffers(1, &resolveFbo);
            glGenTextures(1, &resolveTex);
        }

        glBindTexture(GL_TEXTURE_2D, resolveTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g_windowWidth, g_windowHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindTexture(GL_TEXTURE_2D, 0);

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, resolveTex, 0);

        resolveW = g_windowWidth;
        resolveH = g_windowHeight;
    }

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
    glBlitFramebuffer(0, 0, g_windowWidth, g_windowHeight, 0, 0, g_windowWidth, g_windowHeight,
        GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
    glBlitFramebuffer(g_portViewX, g_portViewY, g_portViewX + g_portViewW, g_portViewY + g_portViewH,
        x, y + h, x + w, y, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

/* Part of the view, (sx, sy, sw, sh) in its pixels with the top row first,
 * into the bound draw framebuffer at the same place (its first row the top
 * of the view): only that part is resolved when the window is
 * multisampled. */
static void blit_window_part(int sx, int sy, int sw, int sh)
{
    static GLuint resolveFbo;
    static GLuint resolveRb;
    static int resolveW, resolveH;
    static int samples = -1;
    static int samplesW, samplesH;
    GLint drawFbo = 0;
    const int srcX0 = g_portViewX + sx;
    const int srcY0 = g_portViewY + g_portViewH - (sy + sh);

    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    /* GL_SAMPLES describes the draw framebuffer: ask about the window, once
     * per window size (the antialiasing setting needs a restart) */
    if ((samples < 0) || (samplesW != g_windowWidth) || (samplesH != g_windowHeight))
    {
        GLint s = 0;

        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glGetIntegerv(GL_SAMPLES, &s);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
        samples = s;
        samplesW = g_windowWidth;
        samplesH = g_windowHeight;
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    if (samples <= 1)
    {
        glBlitFramebuffer(srcX0, srcY0, srcX0 + sw, srcY0 + sh, sx, sy + sh, sx + sw, sy,
            GL_COLOR_BUFFER_BIT, GL_NEAREST);
        return;
    }

    /* a multisampled resolve keeps its size and place */
    if ((resolveFbo == 0) || (resolveW != g_windowWidth) || (resolveH != g_windowHeight))
    {
        if (resolveFbo == 0)
        {
            glGenFramebuffers(1, &resolveFbo);
            glGenRenderbuffers(1, &resolveRb);
        }

        glBindRenderbuffer(GL_RENDERBUFFER, resolveRb);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, g_windowWidth, g_windowHeight);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, resolveRb);

        resolveW = g_windowWidth;
        resolveH = g_windowHeight;
    }

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolveFbo);
    glBlitFramebuffer(srcX0, srcY0, srcX0 + sw, srcY0 + sh, srcX0, srcY0, srcX0 + sw, srcY0 + sh,
        GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, resolveFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
    glBlitFramebuffer(srcX0, srcY0, srcX0 + sw, srcY0 + sh, sx, sy + sh, sx + sw, sy,
        GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

/* Screenshot key (F12): taken from the next frame, just before it is shown
 * (after the swap the window's contents are undefined). */
void port_save_screenshot(const unsigned char *rgba, int w, int h);   /* port/src/native/screenshot.c */

static int screenshotPending;

void PsyX_PortRequestScreenshot(void)
{
    screenshotPending = 1;
}

/* --- the last frame shown ---------------------------------------------------
 * On PSX the screen is a part of VRAM, so the picture being shown can be
 * copied, used as a texture and drawn over. PsyCross shows frames from the
 * window, whose contents are gone after the swap, and never puts them into
 * its VRAM copy. Each frame shown is kept here (view-sized, single-sampled)
 * so that it can be:
 *  - copied into VRAM (PsyX_PortStoreShownFrame), and
 *  - put back into the window before drawing (PsyX_PortRestoreShownFrame)
 *    when the game keeps drawing over the shown picture.
 * Used by the spectral death effect (UNDRWRLD.c). */
int g_port_keep_frame;  /* set by port/src/gpu_hooks.c for frames the game drew */

static GLuint shownFbo;
static GLuint shownTex;
static int shownW, shownH;
static int shownValid;

static void keep_shown_frame(void)
{
    GLint readFbo = 0;
    GLint drawFbo = 0;
    int w = g_portViewW;
    int h = g_portViewH;

    if ((w <= 0) || (h <= 0))
    {
        return;
    }

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    if (shownFbo == 0)
    {
        glGenFramebuffers(1, &shownFbo);
        glGenTextures(1, &shownTex);
    }

    if ((shownW != w) || (shownH != h))
    {
        glBindTexture(GL_TEXTURE_2D, shownTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        /* drawn back at its own size (draw_shown_frame) */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, shownFbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, shownTex, 0);
        shownW = w;
        shownH = h;
    }

    /* resolved if multisampled; flipped, so the texture's first row is the
     * top of the picture */
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, shownFbo);
    PsyX_PortBlitFromWindow(0, 0, w, h);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
    shownValid = 1;
}

/* A multisampled window can't be blitted into: the kept frame is drawn
 * into it as a textured quad instead, at full resolution. (The VRAM way,
 * at PSX resolution, smeared it more with each frame the effect drew over
 * it.) Returns 0 if the shader can't be made. */
static int draw_shown_frame(void)
{
    static GLuint program;
    static GLuint vao;
    static GLuint vbo;
    static int ready;
    GLint oldProgram, oldVao, oldTexture, oldActive, oldBuffer, viewport[4];
    GLboolean blend, depth, scissor, stencil, cull;

    if (ready == 0)
    {
        static const char *vs_src =
            "#version 140\n"
            "in vec2 a_pos;\n"
            "out vec2 v_uv;\n"
            "void main()\n"
            "{\n"
            "    v_uv = vec2((a_pos.x + 1.0) * 0.5, (1.0 - a_pos.y) * 0.5);\n"
            "    gl_Position = vec4(a_pos, 0.0, 1.0);\n"
            "}\n";
        static const char *fs_src =
            "#version 140\n"
            "in vec2 v_uv;\n"
            "out vec4 o_color;\n"
            "uniform sampler2D u_tex;\n"
            "void main()\n"
            "{\n"
            "    o_color = vec4(texture(u_tex, v_uv).rgb, 1.0);\n"
            "}\n";
        static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        GLint ok = 0;
        GLint vao0 = 0;
        GLint buf0 = 0;

        glShaderSource(vs, 1, &vs_src, NULL);
        glCompileShader(vs);
        glShaderSource(fs, 1, &fs_src, NULL);
        glCompileShader(fs);

        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glBindAttribLocation(program, 0, "a_pos");
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        glGetProgramiv(program, GL_LINK_STATUS, &ok);

        if (!ok)
        {
            ready = -1;
            return 0;
        }

        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao0);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf0);
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
        glBindVertexArray(vao0);
        glBindBuffer(GL_ARRAY_BUFFER, buf0);
        ready = 1;
    }

    if (ready < 0)
    {
        return 0;
    }

    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    blend = glIsEnabled(GL_BLEND);
    depth = glIsEnabled(GL_DEPTH_TEST);
    scissor = glIsEnabled(GL_SCISSOR_TEST);
    stencil = glIsEnabled(GL_STENCIL_TEST);
    cull = glIsEnabled(GL_CULL_FACE);

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);

    glViewport(g_portViewX, g_portViewY, g_portViewW, g_portViewH);
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "u_tex"), 0);
    glBindTexture(GL_TEXTURE_2D, shownTex);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glUseProgram(oldProgram);
    glBindVertexArray(oldVao);
    glBindBuffer(GL_ARRAY_BUFFER, oldBuffer);
    glBindTexture(GL_TEXTURE_2D, oldTexture);
    glActiveTexture(oldActive);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

    if (blend) glEnable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (stencil) glEnable(GL_STENCIL_TEST);
    if (cull) glEnable(GL_CULL_FACE);

    return 1;
}

/* Puts the last frame shown back into the window's view. Returns 0 when
 * that cannot be done by a blit (a multisampled window cannot be blitted
 * into); the caller then draws it from VRAM instead. */
int PsyX_PortRestoreShownFrame(void)
{
    GLint readFbo = 0;
    GLint drawFbo = 0;
    GLint samples = 0;
    GLboolean scissor;

    if (g_port_software)
    {
        return 1;       /* it is still in VRAM */
    }

    scissor = glIsEnabled(GL_SCISSOR_TEST);

    if (!shownValid || (shownW != g_portViewW) || (shownH != g_portViewH))
    {
        return 1;
    }

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glGetIntegerv(GL_SAMPLES, &samples);

    if (samples > 1)
    {
        /* into the window (still bound for drawing) */
        int drawn = draw_shown_frame();

        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
        return drawn;
    }
    glDisable(GL_SCISSOR_TEST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, shownFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, shownW, shownH, g_portViewX, g_portViewY + shownH, g_portViewX + shownW, g_portViewY,
        GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);

    if (scissor)
    {
        glEnable(GL_SCISSOR_TEST);
    }

    return 1;
}

static void store_fbo_to_vram(GLuint srcFbo, int srcW, int srcH, int x, int y, int w, int h, int uploadNow);

/* Writes the last frame shown into VRAM at (x, y, w, h), scaled to it. */
void PsyX_PortStoreShownFrame(int x, int y, int w, int h)
{
    if (g_port_software)
    {
        port_software_keep_shown(x, y, w, h);
        return;
    }

    if (!shownValid)
    {
        return;
    }

    store_fbo_to_vram(shownFbo, shownW, shownH, x, y, w, h, 0);
}

/* --- textures read from the buffer being drawn ------------------------------
 * On PSX the frame is drawn into VRAM, so a polygon can be textured with
 * what is already drawn: the game draws a see-through object (the urn
 * Raziel aims to throw) as the picture behind it, then adds the object's
 * texture. PsyCross draws all of a frame's polygons into the window at the
 * end, and its VRAM never holds the frame. So before a polygon textured
 * from the draw buffer (PsyX_GPU.cpp, AddSplit), what is collected so far
 * is drawn, and the part of the window it reads is copied into the draw
 * buffer's place in VRAM (PsyX_PortStoreWindowToVRAM). */
static int drawnSinceCopy;  /* other polygons collected since the copies below */

/* the parts of VRAM copied since other polygons were collected (VRAM
 * coordinates); one being read again needs no new copy */
#define MAX_COPIED 32
static RECT16 copied[MAX_COPIED];
static int copiedCount;
static RECT16 pendingCopy;  /* the part the polygon being added reads */

/* the primitive being added (PsyX_GPU.cpp, ParsePrimitive), for the
 * texture coordinates a polygon reads */
static const P_TAG *currentPrim;

void PsyX_PortNotePrim(const void *prim)
{
    currentPrim = (const P_TAG *)prim;
}

extern "C" int port_feedback_allowed(int pageY);     /* port/src/gpu_hooks.c */

static void uv_bounds(const unsigned char *const *uv, int n, int *u0, int *v0, int *u1, int *v1)
{
    int i;

    *u0 = *v0 = 255;
    *u1 = *v1 = 0;

    for (i = 0; i < n; i++)
    {
        if (uv[i][0] < *u0) *u0 = uv[i][0];
        if (uv[i][0] > *u1) *u1 = uv[i][0];
        if (uv[i][1] < *v0) *v0 = uv[i][1];
        if (uv[i][1] > *v1) *v1 = uv[i][1];
    }
}

/* The texels of its page the current primitive reads, (u0, v0) to (u1, v1)
 * inclusive; the whole page if not known. */
static void prim_texels(int *u0, int *v0, int *u1, int *v1)
{
    const unsigned char *uv[4];
    int n = 0;

    if (currentPrim != NULL)
    {
        switch (currentPrim->code & 0xFC)
        {
        case 0x24: { const POLY_FT3 *p = (const POLY_FT3 *)currentPrim; uv[0] = &p->u0; uv[1] = &p->u1; uv[2] = &p->u2; n = 3; break; }
        case 0x2C: { const POLY_FT4 *p = (const POLY_FT4 *)currentPrim; uv[0] = &p->u0; uv[1] = &p->u1; uv[2] = &p->u2; uv[3] = &p->u3; n = 4; break; }
        case 0x34: { const POLY_GT3 *p = (const POLY_GT3 *)currentPrim; uv[0] = &p->u0; uv[1] = &p->u1; uv[2] = &p->u2; n = 3; break; }
        case 0x3C: { const POLY_GT4 *p = (const POLY_GT4 *)currentPrim; uv[0] = &p->u0; uv[1] = &p->u1; uv[2] = &p->u2; uv[3] = &p->u3; n = 4; break; }
        case 0x64:
        {
            const SPRT *p = (const SPRT *)currentPrim;
            *u0 = p->u0; *v0 = p->v0;
            *u1 = p->u0 + p->w - 1; *v1 = p->v0 + p->h - 1;
            if (*u1 > 255) *u1 = 255;
            if (*v1 > 255) *v1 = 255;
            return;
        }
        default:
            break;
        }
    }

    if (n == 0)
    {
        *u0 = *v0 = 0;
        *u1 = *v1 = 255;
        return;
    }

    uv_bounds(uv, n, u0, v0, u1, v1);
}

static int rect_inside(const RECT16 *a, const RECT16 *b)
{
    return (a->x >= b->x) && (a->y >= b->y) && (a->x + a->w <= b->x + b->w) && (a->y + a->h <= b->y + b->h);
}

/* Called for each polygon added (AddSplit), with its texture page, or -1
 * for untextured ones. 0: it does not read the draw buffer. 1: it does, and
 * the last copy is still good. 2: copy the window into VRAM before it, the
 * part PsyX_PortStoreWindowToVRAM is then given. Every polygon textured from the
 * draw buffer reads what is drawn up to it, as on PSX: the force orb's
 * rings and the warp gate's when it changes destination (FX_DrawRing2) are
 * drawn as the picture behind them, a polygon at a time at their own
 * depths among the room's, some 140 a frame. Only the part each one reads
 * is copied (a whole window each, resolved when antialiased, made the warp
 * gate crawl), and not again while nothing else was drawn. */
int PsyX_PortReadsDrawBuffer(int tpage, const RECT16 *clip)
{
    int px = (tpage & 0xF) * 64;
    int py = ((tpage >> 4) & 1) * 256;
    int u0, v0, u1, v1;
    int x0, y0, x1, y1;
    RECT16 r;
    int i;

    if ((tpage < 0) || (tpage & 0x8000) || (((tpage >> 7) & 3) != 2) || !port_feedback_allowed(py) ||
        /* the 256 x 256 texture page overlaps the area being drawn */
        (px >= clip->x + clip->w) || (px + 256 <= clip->x) || (py >= clip->y + clip->h) || (py + 256 <= clip->y))
    {
        drawnSinceCopy = 1;
        return 0;
    }

    /* the texels read, a texel more around them for filtering, within the
     * area drawn (the window holds only that) */
    prim_texels(&u0, &v0, &u1, &v1);

    x0 = px + u0 - 1;
    y0 = py + v0 - 1;
    x1 = px + u1 + 2;
    y1 = py + v1 + 2;

    if (x0 < clip->x) x0 = clip->x;
    if (y0 < clip->y) y0 = clip->y;
    if (x1 > clip->x + clip->w) x1 = clip->x + clip->w;
    if (y1 > clip->y + clip->h) y1 = clip->y + clip->h;

    if ((x1 <= x0) || (y1 <= y0))
    {
        return 0;
    }

    r.x = (short)x0;
    r.y = (short)y0;
    r.w = (short)(x1 - x0);
    r.h = (short)(y1 - y0);

    if (drawnSinceCopy)
    {
        copiedCount = 0;
        drawnSinceCopy = 0;
    }

    for (i = 0; i < copiedCount; i++)
    {
        if (rect_inside(&r, &copied[i]))
        {
            return 1;
        }
    }

    if (copiedCount < MAX_COPIED)
    {
        copied[copiedCount++] = r;
    }

    pendingCopy = r;
    return 2;
}

/* The picture in srcTex (first row at the top) drawn straight into the VRAM
 * texture the next polygons read, at (x, y, w, h), each texel packed as
 * GR_CopyRGBAFramebufferToVRAM packs it: no read back to the CPU, which
 * stalled until the GPU had drawn everything before it, up to some 30 times
 * a frame for the force orb's rings. The CPU's copy of VRAM keeps what it
 * had: the next full upload (GR_UpdateVRAM) puts that back, and by then the
 * frame is over. Only the part of srcTex from (u0, v0) to (u1, v1) (0 to 1)
 * is read. Returns 0 if it can't be done (the caller reads back). */
static int draw_into_vram(GLuint srcTex, int x, int y, int w, int h, float u0, float v0, float u1, float v1)
{
    static GLuint program;
    static GLuint vao;
    static GLuint vbo;
    static GLuint fbo;
    static int ready;
    GLint oldProgram, oldVao, oldTexture, oldActive, oldBuffer, oldDrawFbo, viewport[4];
    GLboolean blend, depth, scissor, stencil, cull;

    if ((x < 0) || (y < 0) || (w <= 0) || (h <= 0) || (x + w > VRAM_WIDTH) || (y + h > VRAM_HEIGHT))
    {
        return 0;
    }

    if (ready == 0)
    {
        static const char *vs_src =
            "#version 140\n"
            "in vec2 a_pos;\n"
            "out vec2 v_uv;\n"
            "uniform vec4 u_part;\n"
            "void main()\n"
            "{\n"
            "    v_uv = mix(u_part.xy, u_part.zw, (a_pos + 1.0) * 0.5);\n"
            "    gl_Position = vec4(a_pos, 0.0, 1.0);\n"
            "}\n";
        /* 5 bits a channel, the first one read into the high bits, the
         * mask bit as that function sets it ((r == g) == b), stored as the
         * two bytes GR_UpdateVRAM uploads (GL_RG, normalised) */
        static const char *fs_src =
            "#version 140\n"
            "in vec2 v_uv;\n"
            "out vec4 o_color;\n"
            "uniform sampler2D u_tex;\n"
            "void main()\n"
            "{\n"
            "    vec3 c = texture(u_tex, v_uv).rgb;\n"
            "    int r8 = int(floor(c.r * 255.0 + 0.5));\n"
            "    int g8 = int(floor(c.g * 255.0 + 0.5));\n"
            "    int b8 = int(floor(c.b * 255.0 + 0.5));\n"
            "    int lo5 = r8 >> 3;\n"
            "    int mid5 = g8 >> 3;\n"
            "    int hi5 = b8 >> 3;\n"
            "    int eq = (lo5 == mid5) ? 1 : 0;\n"
            "    int a = (eq == hi5) ? 1 : 0;\n"
            "    int v = lo5 | (mid5 << 5) | (hi5 << 10) | (a << 15);\n"
            "    o_color = vec4(float(v & 255) / 255.0, float((v >> 8) & 255) / 255.0, 0.0, 1.0);\n"
            "}\n";
        static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        GLint ok = 0;
        GLint vao0 = 0;
        GLint buf0 = 0;

        glShaderSource(vs, 1, &vs_src, NULL);
        glCompileShader(vs);
        glShaderSource(fs, 1, &fs_src, NULL);
        glCompileShader(fs);

        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glBindAttribLocation(program, 0, "a_pos");
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        glGetProgramiv(program, GL_LINK_STATUS, &ok);

        if (!ok)
        {
            ready = -1;
            return 0;
        }

        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao0);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf0);
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
        glBindVertexArray(vao0);
        glBindBuffer(GL_ARRAY_BUFFER, buf0);
        glGenFramebuffers(1, &fbo);
        ready = 1;
    }

    if (ready < 0)
    {
        return 0;
    }

    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldDrawFbo);

    /* the VRAM texture in use changes with each full upload */
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_vramTexture, 0);

    if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDrawFbo);
        ready = -1;
        return 0;
    }

    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldBuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);
    blend = glIsEnabled(GL_BLEND);
    depth = glIsEnabled(GL_DEPTH_TEST);
    scissor = glIsEnabled(GL_SCISSOR_TEST);
    stencil = glIsEnabled(GL_STENCIL_TEST);
    cull = glIsEnabled(GL_CULL_FACE);

    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);

    /* texture row 0 is VRAM row 0, the top of the picture */
    glViewport(x, y, w, h);
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "u_tex"), 0);
    glUniform4f(glGetUniformLocation(program, "u_part"), u0, v0, u1, v1);
    glBindTexture(GL_TEXTURE_2D, srcTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glUseProgram(oldProgram);
    glBindVertexArray(oldVao);
    glBindBuffer(GL_ARRAY_BUFFER, oldBuffer);
    glBindTexture(GL_TEXTURE_2D, oldTexture);
    glActiveTexture(oldActive);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, oldDrawFbo);

    if (blend) glEnable(GL_BLEND);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (scissor) glEnable(GL_SCISSOR_TEST);
    if (stencil) glEnable(GL_STENCIL_TEST);
    if (cull) glEnable(GL_CULL_FACE);

    return 1;
}

void PsyX_PortStoreWindowToVRAM(int x, int y, int w, int h)
{
    static GLuint fbo;
    static GLuint tex;
    static int texW, texH;
    GLint readFbo = 0;
    GLint drawFbo = 0;
    int vw = g_portViewW;
    int vh = g_portViewH;

    if ((vw <= 0) || (vh <= 0))
    {
        return;
    }

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    if (fbo == 0)
    {
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
    }

    if ((texW != vw) || (texH != vh))
    {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, vw, vh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        texW = vw;
        texH = vh;
    }

    /* the part of the window over the part of VRAM read (pendingCopy, in
     * the area drawn, x y w h, which the view shows), with a pixel or two
     * around it for filtering; resolved if multisampled, first row at the
     * top, where a whole copy would put it */
    RECT16 r = pendingCopy;

    if ((r.w <= 0) || (r.h <= 0) || (r.x < x) || (r.y < y) || (r.x + r.w > x + w) || (r.y + r.h > y + h))
    {
        r.x = (short)x;
        r.y = (short)y;
        r.w = (short)w;
        r.h = (short)h;
    }

    int sx0 = (int)floor((double)(r.x - x) * vw / w) - 2;
    int sy0 = (int)floor((double)(r.y - y) * vh / h) - 2;
    int sx1 = (int)ceil((double)(r.x + r.w - x) * vw / w) + 2;
    int sy1 = (int)ceil((double)(r.y + r.h - y) * vh / h) + 2;

    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > vw) sx1 = vw;
    if (sy1 > vh) sy1 = vh;

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    blit_window_part(sx0, sy0, sx1 - sx0, sy1 - sy0);

    /* An upload still pending (a picture loaded into VRAM earlier in the
     * frame) would otherwise be made right after this (the caller's
     * GR_UpdateVRAM): it switches to the other VRAM texture and fills it
     * from the CPU's VRAM, which never gets the window drawn on the GPU.
     * The polygons after it then read the draw buffer as it was (the urn
     * Raziel aims to throw: solid coloured triangles). Made first, the
     * window goes into the texture they read. */
    GR_UpdateVRAM();

    if (!draw_into_vram(tex, r.x, r.y, r.w, r.h,
            (float)(r.x - x) / w, (float)(r.y - y) / h, (float)(r.x + r.w - x) / w, (float)(r.y + r.h - y) / h))
    {
        /* read back: all of it */
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        PsyX_PortBlitFromWindow(0, 0, vw, vh);
        store_fbo_to_vram(fbo, vw, vh, x, y, w, h, 1);
    }

    pendingCopy.w = 0;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
}

/* a new frame: the next one may need it again (PsyX_PortAfterSwap) */
static void feedback_new_frame(void)
{
    copiedCount = 0;
    drawnSinceCopy = 0;
}

/* srcW x srcH of srcFbo (first row the top of the picture) into VRAM at
 * (x, y, w, h), scaled to it */
static void store_fbo_to_vram(GLuint srcFbo, int srcW, int srcH, int x, int y, int w, int h, int uploadNow)
{
    static GLuint fbo;
    static GLuint tex;
    static int texW, texH;
    GLint readFbo = 0;
    GLint drawFbo = 0;
    GLint packAlign = 4;
    unsigned int *pixels;

    if ((x < 0) || (y < 0) || (w <= 0) || (h <= 0) || (x + w > 1024) || (y + h > 512))
    {
        return;
    }

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    if (fbo == 0)
    {
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
    }

    if ((texW != w) || (texH != h))
    {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        texW = w;
        texH = h;
    }

    /* scaled down; rows stay top first, as in VRAM */
    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glBlitFramebuffer(0, 0, srcW, srcH, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_LINEAR);

    pixels = (unsigned int *)malloc((size_t)w * h * 4);

    if (pixels != NULL)
    {
        glGetIntegerv(GL_PACK_ALIGNMENT, &packAlign);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glPixelStorei(GL_PACK_ALIGNMENT, packAlign);

        if (uploadNow)
        {
            /* into VRAM, and only that rectangle into the VRAM texture the
             * next polygons read (GR_UpdateVRAM would upload all of VRAM:
             * up to some 30 times a frame for the force orb's rings) */
            GLint rowLength = 0;
            GLint unpackAlign = 4;

            GR_CopyRGBAFramebufferToVRAM(pixels, x, y, w, h, 0, 0);

            glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rowLength);
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlign);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, VRAM_WIDTH);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            GLint oldTexture = 0;

            glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
            glBindTexture(GL_TEXTURE_2D, g_vramTexture);
            glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, VRAM_FORMAT, GL_UNSIGNED_BYTE, &vram[(y * VRAM_WIDTH) + x]);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);
            glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlign);
            glBindTexture(GL_TEXTURE_2D, oldTexture);
        }
        else
        {
            GR_CopyRGBAFramebufferToVRAM(pixels, x, y, w, h, 1, 0);
        }

        free(pixels);
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
}

/* REWRAITHED_PACELOG: how long each picture stayed up (the time between one
 * swap returning and the next), every 300 pictures, in display refreshes
 * of the window's display */
void PsyX_PortAfterSwap(void)
{
    static int enabled = -1;
    static Uint64 last;
    static int counts[6];
    static int total;
    Uint64 now;
    double ms;
    double refresh = 1000.0 / 60.0;
    SDL_DisplayMode mode;

    feedback_new_frame();

    if (enabled < 0)
    {
        enabled = (getenv("REWRAITHED_PACELOG") != NULL);
    }

    if (!enabled)
    {
        return;
    }

    now = SDL_GetPerformanceCounter();

    if (last != 0)
    {
        int bucket;

        if ((SDL_GetWindowDisplayMode(g_window, &mode) == 0) && (mode.refresh_rate > 0))
        {
            refresh = 1000.0 / mode.refresh_rate;
        }

        ms = (double)(now - last) * 1000.0 / (double)SDL_GetPerformanceFrequency();
        bucket = (int)(ms / refresh + 0.5);

        if (bucket > 5)
        {
            bucket = 5;
        }

        counts[bucket]++;

        if (++total == 300)
        {
            printf("[rewraithed] pace (refreshes per picture): 0:%d 1:%d 2:%d 3:%d 4:%d 5+:%d\n",
                counts[0], counts[1], counts[2], counts[3], counts[4], counts[5]);
            memset(counts, 0, sizeof(counts));
            total = 0;
        }
    }

    last = now;
}

void PsyX_PortBeforeSwap(void)
{
    static GLuint fbo;
    static GLuint tex;
    static int texW, texH;
    GLint readFbo = 0;
    GLint drawFbo = 0;
    GLint packAlign = 4;
    int w = g_portViewW;
    int h = g_portViewH;
    unsigned char *pixels;

    if (g_port_software)
    {
        g_port_keep_frame = 0;

        if (screenshotPending)
        {
            screenshotPending = 0;
            port_software_screenshot();
        }

        return;
    }

    /* only frames the game drew: pictures shown straight from the VRAM copy
     * (port/src/gpu_hooks.c) would be the empty pages PsyCross keeps there */
    if (g_port_keep_frame)
    {
        g_port_keep_frame = 0;
        keep_shown_frame();
    }

    if (!screenshotPending)
    {
        return;
    }

    screenshotPending = 0;

    if ((w <= 0) || (h <= 0))
    {
        w = g_windowWidth;
        h = g_windowHeight;
        g_portViewX = 0;
        g_portViewY = 0;
        g_portViewW = w;
        g_portViewH = h;
    }

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);

    if (fbo == 0)
    {
        glGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
    }

    if ((texW != w) || (texH != h))
    {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindTexture(GL_TEXTURE_2D, 0);
        texW = w;
        texH = h;
    }

    /* the view rectangle, resolved if multisampled, top row first */
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    PsyX_PortBlitFromWindow(0, 0, w, h);

    pixels = (unsigned char *)malloc((size_t)w * h * 4);

    if (pixels != NULL)
    {
        glGetIntegerv(GL_PACK_ALIGNMENT, &packAlign);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glPixelStorei(GL_PACK_ALIGNMENT, packAlign);

        port_save_screenshot(pixels, w, h);
        free(pixels);
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
}

/* Window pixels per PSX pixel for the dither pattern of the next draw:
 * 1 off screen (drawn at PSX resolution), else view height / PSX height. */
void PsyX_PortSetDitherScale(int onScreen)
{
    GLint program = 0;
    GLint loc;
    float scale = 1.0f;

    if (onScreen && (activeDispEnv.disp.h > 0) && (g_portViewH > 0))
    {
        scale = (float)g_portViewH / (float)activeDispEnv.disp.h;
    }

    glGetIntegerv(GL_CURRENT_PROGRAM, &program);

    if (program == 0)
    {
        return;
    }

    loc = glGetUniformLocation((GLuint)program, "ditherScale");

    if (loc >= 0)
    {
        glUniform1f(loc, scale);
    }
}

/* --- input added to the keyboard's ---------------------------------------
 * Set by port/src/pc_main.c from the settings: a second key for each pad
 * button and the mouse button of each mouse action (SDL numbers, 0 none).
 * In the menus (set each frame by port/src/input_hooks.c), Enter also
 * selects, as Cross. Pad bits are active low, like the pad's. Called from
 * PsyX_Pad_UpdateKeyboardInput. */
int g_port_alt_keys[14];    /* SDL scancodes, in the order of BIND_* */
int g_port_mouse[3];        /* attack, telekinesis, aim */
int g_port_menu_enter = 1;    /* the game starts in the logos */

static const u_short port_bind_bits[14] = {
    0x10, 0x40, 0x80, 0x20,         /* up, down, left, right */
    0x4000, 0x2000, 0x8000, 0x1000, /* cross, circle, square, triangle */
    0x400, 0x100, 0x800, 0x200,     /* L1, L2, R1, R2 */
    0x1, 0x8,                       /* select, start */
};

/* square (attack), triangle (telekinesis), L2 + R2 (aim) */
static const u_short port_mouse_bits[3] = { 0x8000, 0x1000, 0x100 | 0x200 };

u_short PsyX_PortExtraButtons(void)
{
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    u_short ret = 0xFFFF;
    int i;

    for (i = 0; i < 14; i++)
    {
        if ((g_port_alt_keys[i] > 0) && keys[g_port_alt_keys[i]])
        {
            ret &= ~port_bind_bits[i];
        }
    }

    if (g_port_menu_enter && (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER]))
    {
        ret &= ~0x4000;     /* Cross */
    }

    /* the mouse, while the game window has the focus */
    if ((g_window != NULL) && (SDL_GetMouseFocus() == g_window))
    {
        Uint32 buttons = SDL_GetMouseState(NULL, NULL);

        for (i = 0; i < 3; i++)
        {
            if ((g_port_mouse[i] > 0) && (buttons & SDL_BUTTON(g_port_mouse[i])))
            {
                ret &= ~port_mouse_bits[i];
            }
        }
    }

    return ret;
}

/* --- textures from outside VRAM ---------------------------------------------
 * RGBA textures the game side registers (port/src/dc_models.c: the
 * Dreamcast models' textures), drawn for primitives whose texture page has
 * bit 15 set (port/textures.h; fixup in PsyX_GPU.cpp, AddSplit). The
 * GL texture is made on first use, on the thread that draws. */
#define PORT_EXT_TEXTURES (PORT_MAP_SLOT + 1)

extern "C++" TextureID g_lastBoundTexture;    /* PsyX_render.cpp */

static unsigned char *ext_rgba[PORT_EXT_TEXTURES];
static int ext_width[PORT_EXT_TEXTURES];
static int ext_height[PORT_EXT_TEXTURES];
static TextureID ext_texture[PORT_EXT_TEXTURES];
static bool ext_changed[PORT_EXT_TEXTURES];

/* Between frames: a slot can get another texture (skybox.c). */
void PsyX_PortSetExtTexture(int slot, const unsigned char *rgba, int width, int height)
{
    size_t size = (size_t)width * height * 4;

    if ((slot < 0) || (slot >= PORT_EXT_TEXTURES))
    {
        return;
    }

    free(ext_rgba[slot]);
    ext_rgba[slot] = (unsigned char *)malloc(size);
    ext_changed[slot] = true;

    if (ext_rgba[slot] != NULL)
    {
        memcpy(ext_rgba[slot], rgba, size);
        ext_width[slot] = width;
        ext_height[slot] = height;
    }
}

/* its RGBA pixels, for the Software renderer; NULL when the slot has none */
const unsigned char *PsyX_PortExtPixels(int slot, int *width, int *height)
{
    if ((slot < 0) || (slot >= PORT_EXT_TEXTURES) || (ext_rgba[slot] == NULL))
    {
        return NULL;
    }

    *width = ext_width[slot];
    *height = ext_height[slot];

    return ext_rgba[slot];
}

/* 0 when the slot has no texture: the primitive is drawn from VRAM */
TextureID PsyX_PortExtTexture(int slot, int *width, int *height)
{
    if ((slot < 0) || (slot >= PORT_EXT_TEXTURES) || (ext_rgba[slot] == NULL))
    {
        return 0;
    }

    if (ext_changed[slot])
    {
        ext_changed[slot] = false;

        if (ext_texture[slot] != 0)
        {
            GR_DestroyTexture(ext_texture[slot]);
        }

        ext_texture[slot] = GR_CreateRGBATexture(ext_width[slot], ext_height[slot], ext_rgba[slot]);
        g_lastBoundTexture = 0;     /* making one leaves none bound */
    }

    *width = ext_width[slot];
    *height = ext_height[slot];

    return ext_texture[slot];
}

int PsyX_PortTextureFilter(void)
{
    return (g_port_force_filter >= 0) ? g_port_force_filter : g_cfg_bilinearFiltering;
}

}
