// The GPU drawing backend (OpenGL ES 3), shared by the console (EGL on the
// default window, gfx_gl_switch.c) and the host check (an offscreen
// framebuffer, tools/gltest). Draws the 1920x1080 framebuffer space of gfx.h
// scaled to whatever size the surface has.
#pragma once

#include <stdbool.h>

// With a current GL context: compiles the shader and makes the buffers.
bool gfxGlSetup(void);
void gfxGlTeardown(void);

// Starts a frame on the bound framebuffer, width x height pixels.
void gfxGlBeginFrame(int width, int height);
// Sends what's batched. The caller then presents (or reads back).
void gfxGlEndFrame(void);

// For inkgl.c, which draws with programs of its own: gfxFlush before its GL calls, gfxGlRestore after.
void gfxFlush(void);
void gfxGlRestore(void);
void gfxGlBindScreen(void);
// The screen's size, pixels, and the clip in use (framebuffer pixels: x0, y0, x1, y1).
void gfxGlScreen(int *width, int *height, float clip[4]);
// A texture (its first row at the top) over x, y, w, h, framebuffer pixels.
void gfxGlDrawTexture(unsigned texture, float x, float y, float w, float h);
// What frames are drawn to: 0 (the window) unless the host check says another.
void gfxGlSetFramebuffer(unsigned framebuffer);
