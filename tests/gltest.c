// SPDX-License-Identifier: AGPL-3.0-or-later
// The GPU's ink (inkgl.c, with Mesa's software OpenGL ES) against the CPU's:
// tiles of made-up pages at several zooms, strokes added to a tile, and the
// screen with its tiles and a stroke being drawn. At most 0.5 % of the pixels may differ by more than 2 of 255.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gfx.h"
#include "gfx_gl.h"
#include "helpers.h"
#include "font_regular_ttf.h"
#include "inkcpu.h"
#include "inktext.h"
#include "pagesize.h"
#include "pixel.h"
#include "tiles.h"

#define CLOSE_ENOUGH 2
#define OFF_MAX 0.5  // Percent.
#define TILE_AREA (TILE_PIXELS * TILE_PIXELS)

int g_failures, g_checks;

static GLuint g_fbo;
static uint32_t g_cpu[GFX_FB_WIDTH * GFX_FB_HEIGHT], g_gpu[GFX_FB_WIDTH * GFX_FB_HEIGHT],
    g_flipped[GFX_FB_WIDTH * GFX_FB_HEIGHT];
static uint8_t g_mask[GFX_FB_WIDTH * GFX_FB_HEIGHT];

void gfxSetTarget(uint32_t *pixels, uint32_t stride)
{
    (void)pixels, (void)stride;
}

static bool setup(void)
{
    PFNEGLGETPLATFORMDISPLAYEXTPROC get = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay display = get ? get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL) : EGL_NO_DISPLAY;
    if (!eglInitialize(display, NULL, NULL))
        return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint config_attributes[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                                        EGL_NONE};
    const EGLint context_attributes[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE};
    EGLConfig config;
    EGLint count;
    eglChooseConfig(display, config_attributes, &config, 1, &count);
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
    if (context == EGL_NO_CONTEXT || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context))
        return false;
    GLuint color;
    glGenRenderbuffers(1, &color);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, GFX_FB_WIDTH, GFX_FB_HEIGHT);
    glGenFramebuffers(1, &g_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    gfxGlSetFramebuffer(g_fbo);
    printf("%s\n", (const char *)glGetString(GL_VERSION));
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE && gfxGlSetup() && inkDrawInit();
}

static void writePpm(const char *name, const char *which, const uint32_t *pixels, int w, int h)
{
    char path[160];
    snprintf(path, sizeof(path), "build/gl-%s-%s.ppm", name, which);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) {
        unsigned char rgb[3] = {pixels[i] & 0xFF, pixels[i] >> 8 & 0xFF, pixels[i] >> 16 & 0xFF};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void compare(const char *name, const uint32_t *cpu, const uint32_t *gpu, int w, int h)
{
    int off = 0, worst = 0;
    for (int i = 0; i < w * h; i++) {
        int most = 0;
        for (int c = 0; c < 24; c += 8) {
            int d = abs((int)(cpu[i] >> c & 0xFF) - (int)(gpu[i] >> c & 0xFF));
            most = d > most ? d : most;
        }
        off += most > CLOSE_ENOUGH;
        worst = most > worst ? most : worst;
    }
    double percent = 100.0 * off / (w * h);
    printf("%-28s off %.4f %%  worst %d\n", name, percent, worst);
    CHECK(percent <= OFF_MAX);
    if (percent > OFF_MAX) {
        writePpm(name, "cpu", cpu, w, h);
        writePpm(name, "gpu", gpu, w, h);
    }
}

static Page busyPage(Paper paper, int strokes, int points)
{
    Page page;
    pageInit(&page);
    page.paper = paper;
    pageDimensions(SIZE_SCREEN, &page.w, &page.h);
    for (int i = 1; i <= strokes; i++) {
        InkItem item = strokeItem(i, points);
        for (int k = 0; i % 5 == 0 && k < item.count; k++)
            item.points[k].r *= 6;
        item.box = inkBoxOf(item.points, item.count);
        CHECK(pageAdd(&page, item, i));
    }
    return page;
}

static void cpuTile(InkView view, const Page *page)
{
    InkTarget t = {g_cpu, TILE_PIXELS, TILE_PIXELS, TILE_PIXELS, g_mask};
    inkCpuPage(&t, view, page);
}

static void tileAt(const char *name, InkView view, const Page *page)
{
    InkTile *tile = inkTileNew();
    CHECK(tile && inkTileRender(tile, view, page, 0) && inkTileRead(tile, g_gpu));
    cpuTile(view, page);
    compare(name, g_cpu, g_gpu, TILE_PIXELS, TILE_PIXELS);
    inkTileFree(tile);
}

static void tiles(void)
{
    static const char *const NAMES[PAPER_COUNT] = {"plain", "ruled", "grid", "dots", "pixels 8",
                                                    "pixels 16", "pixels 32", "pixels 64", "cells 8 px",
                                                    "cells 12 px", "cells 16 px", "cells 24 px"};
    for (int i = 0; i < PAPER_COUNT; i++) {
        Page page = busyPage((Paper)i, 300, 60);
        char name[48];
        snprintf(name, sizeof(name), "%s, whole page", NAMES[i]);
        tileAt(name, (InkView){0, 0, 512.0f / (float)page.w}, &page);
        snprintf(name, sizeof(name), "%s, 1080p", NAMES[i]);
        tileAt(name, (InkView){12000, 5000, 1920.0f / (float)page.w}, &page);
        snprintf(name, sizeof(name), "%s, 8x", NAMES[i]);
        tileAt(name, (InkView){20000.5f, 14000.25f, 8 * 1920.0f / (float)page.w}, &page);
        pageFree(&page);
    }
    Page dense = busyPage(PAPER_PLAIN, 3000, 60);  // More strokes than fit in one batch.
    tileAt("3000 strokes, whole page", (InkView){0, 0, 512.0f / (float)dense.w}, &dense);
    tileAt("3000 strokes, 1080p", (InkView){0, 0, 1920.0f / (float)dense.w}, &dense);
    pageFree(&dense);
}

// Texts among strokes, at several zooms: their coverage is the CPU's in both, so only the composition differs.
static void texts(void)
{
    static const char *const WORDS[4] = {"KaiCanvas", "Línea uno\nline two", "Ñandú 123 !?", "w\n\nW"};
    Page page = busyPage(PAPER_RULED, 200, 40);
    for (int i = 0; i < 60; i++) {
        InkItem item = {.id = 1000 + i, .kind = INK_TEXT, .color = (uint32_t)(i * 0x3A5F17) & 0xFFFFFF,
                        .width = (uint16_t)INK_PT(8 + i % 40), .count = 1};
        item.points = malloc(sizeof(InkPoint));
        item.points[0] = (InkPoint){(i * 7919) % 55000, (i * 3571) % 30000, 0};
        item.text = strdup(WORDS[i % 4]);
        item.box = inkTextBox(&item);
        CHECK(pageAdd(&page, item, 1000 + i));
    }
    tileAt("texts, whole page", (InkView){0, 0, 512.0f / (float)page.w}, &page);
    tileAt("texts, 1080p", (InkView){0, 0, 1920.0f / (float)page.w}, &page);
    tileAt("texts, 8x", (InkView){20000.5f, 14000.25f, 8 * 1920.0f / (float)page.w}, &page);
    tileAt("texts, 40x", (InkView){30000.5f, 9000.25f, 40 * 1920.0f / (float)page.w}, &page);
    pageFree(&page);
}

static void addedToTile(void)
{
    Page page = busyPage(PAPER_GRID, 100, 60);
    InkView view = {0, 0, 1920.0f / (float)page.w};
    InkTile *tile = inkTileNew();
    CHECK(inkTileRender(tile, view, &page, 0));
    for (int i = 101; i <= 110; i++) {
        InkItem item = strokeItem(i, 80);
        CHECK(pageAdd(&page, item, i) && inkTileRender(tile, view, &page, i));
    }
    CHECK(inkTileRead(tile, g_gpu));
    cpuTile(view, &page);
    compare("strokes added one by one", g_cpu, g_gpu, TILE_PIXELS, TILE_PIXELS);
    inkTileFree(tile);
    pageFree(&page);
}

static uint64_t nowNs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static void readScreen(void)
{
    glBindFramebuffer(GL_FRAMEBUFFER, g_fbo);
    glReadPixels(0, 0, GFX_FB_WIDTH, GFX_FB_HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, g_flipped);
    for (int y = 0; y < GFX_FB_HEIGHT; y++)
        memcpy(g_gpu + y * GFX_FB_WIDTH, g_flipped + (GFX_FB_HEIGHT - 1 - y) * GFX_FB_WIDTH, GFX_FB_WIDTH * 4);
}

// The whole screen: the tiles, a stroke over them, and gfx.h's drawing around.
static void screen(void)
{
    static TileCache cache;
    static const float AREA[4] = {0, 0, GFX_FB_WIDTH, GFX_FB_HEIGHT};
    Page page = busyPage(PAPER_RULED, 3000, 60);
    InkItem drawn = strokeItem(5000, 200), marked = strokeItem(5004, 100);
    InkItem words = {.kind = INK_TEXT, .color = 0x8020A0, .width = INK_PT(30), .count = 1};
    words.points = malloc(sizeof(InkPoint));
    words.points[0] = (InkPoint){INK_PT(300), INK_PT(200), 0};
    words.text = strdup("Moving words");
    words.box = inkTextBox(&words);
    InkView view = {0, 0, 1920.0f / (float)page.w};
    tilesInit(&cache);
    for (int frame = 0; frame < 3; frame++) {
        gfxGlBeginFrame(GFX_FB_WIDTH, GFX_FB_HEIGHT);
        gfxFillRect(0, 0, 100, 100, GFX_RGB(10, 200, 30));
        uint64_t start = nowNs();
        tilesShow(&cache, &page, view, 1, AREA, true, nowNs, 60000000000ull);
        inkStrokeShow(view, INK_PEN, 0x1060D0, drawn.points, drawn.count);
        inkStrokeShow(view, INK_HIGHLIGHTER, 0xFFE040, marked.points, marked.count);
        inkItemShow(view, &words);
        gfxSetClip(600, 300, 100, 100);
        inkStrokeShow(view, INK_PEN, 0xFF0000, drawn.points, drawn.count);
        gfxResetClip();
        gfxFillRect(1200, 650, 40, 40, GFX_RGB(200, 20, 30));
        gfxGlEndFrame();
        glFinish();
        printf("frame %d: %d tiles made, %d missing, %.1f ms (software GL)\n", frame, cache.rendered, cache.missing,
               (double)(nowNs() - start) / 1e6);
        CHECK(cache.missing == 0 && (frame == 0 || cache.rendered == 0));
    }
    readScreen();
    InkTarget t = {g_cpu, GFX_FB_WIDTH, GFX_FB_HEIGHT, GFX_FB_WIDTH, g_mask};
    memset(g_mask, 0, sizeof(g_mask));
    inkCpuPage(&t, view, &page);
    inkCpuStroke(&t, view, INK_PEN, 0x1060D0, drawn.points, drawn.count);
    inkCpuStroke(&t, view, INK_HIGHLIGHTER, 0xFFE040, marked.points, marked.count);
    inkCpuItem(&t, view, &words);
    for (int y = 975; y < 1035; y++)
        for (int x = 1800; x < 1860; x++)
            g_cpu[y * GFX_FB_WIDTH + x] = GFX_RGB(200, 20, 30);
    compare("screen", g_cpu, g_gpu, GFX_FB_WIDTH, GFX_FB_HEIGHT);
    CHECK(glGetError() == GL_NO_ERROR);
    tilesFree(&cache);
    inkItemFree(&drawn);
    inkItemFree(&marked);
    inkItemFree(&words);
    pageFree(&page);
}

// Pixel art among strokes: the cells' coverage is the CPU's in both, sharp at every zoom.
static void pixels(void)
{
    Page page = busyPage(PAPER_PIXEL32, 40, 20);
    for (int i = 0; i < 30; i++) {
        InkPoint cells[40];
        int n = 0;
        float y = (float)(i * 1931 % 30000);
        n = pixelLine(&page, (float)(i * 2711 % 50000), y, (float)(i * 2711 % 50000) + 9000, y + 4000, cells, 0, 40);
        InkItem item = {.id = 1000 + i, .kind = INK_PIXELS, .color = (uint32_t)(i * 0x3A5F17) & 0xFFFFFF, .width = 1,
                        .count = n};
        item.points = malloc((size_t)n * sizeof(InkPoint));
        memcpy(item.points, cells, (size_t)n * sizeof(InkPoint));
        item.box = inkBoxOf(item.points, n);
        CHECK(n > 0 && pageAdd(&page, item, 1000 + i));
    }
    tileAt("pixels, whole page", (InkView){0, 0, 512.0f / (float)page.w}, &page);
    tileAt("pixels, 1080p", (InkView){0, 0, 1920.0f / (float)page.w}, &page);
    tileAt("pixels, 8x", (InkView){20000.5f, 14000.25f, 8 * 1920.0f / (float)page.w}, &page);
    pageFree(&page);
}

// Layers: items spread over four, one at 40 % and one at 75 % (whole layers mixed, crossings not darker),
// one hidden; the order is the layers', not the ids'.
static void layers(void)
{
    Page page = busyPage(PAPER_GRID, 400, 60);
    for (int i = 1; i <= 3; i++)
        CHECK(layersInsertAbove(&page.layers, i - 1, i));
    page.layers.at[1].opacity = 40;
    page.layers.at[2].opacity = 75;
    page.layers.at[3].hidden = true;
    for (int i = 0; i < page.item_count; i++)
        page.items[i].layer = (int32_t)(3 - i % 4);
    tileAt("layers, whole page", (InkView){0, 0, 512.0f / (float)page.w}, &page);
    tileAt("layers, 1080p", (InkView){12000, 5000, 1920.0f / (float)page.w}, &page);
    tileAt("layers, 8x", (InkView){20000.5f, 14000.25f, 8 * 1920.0f / (float)page.w}, &page);
    page.layers.at[3].hidden = false;
    page.layers.at[3].opacity = 10;
    tileAt("layers, 10 % on top", (InkView){0, 0, 1920.0f / (float)page.w}, &page);
    pageFree(&page);
}

// The pen's brushes: a pencil's grain and a soft brush's edge fixed to the page, a marker letting through.
static void brushes(void)
{
    static const InkKind KINDS[4] = {INK_PENCIL, INK_MARKER, INK_SOFT, INK_PEN};
    Page page = busyPage(PAPER_RULED, 400, 60);
    for (int i = 0; i < page.item_count; i++)
        page.items[i].kind = KINDS[i % 4];
    tileAt("brushes, whole page", (InkView){0, 0, 512.0f / (float)page.w}, &page);
    tileAt("brushes, 1080p", (InkView){12000, 5000, 1920.0f / (float)page.w}, &page);
    tileAt("brushes, 8x", (InkView){20000.5f, 14000.25f, 8 * 1920.0f / (float)page.w}, &page);
    tileAt("brushes, 32x", (InkView){21000.75f, 15000.5f, 32 * 1920.0f / (float)page.w}, &page);
    pageFree(&page);
}

// Pages of any size: tall, narrow, square, and cells of sizes not in the old list, by every paper.
static void sizes(void)
{
    static const struct {
        int w, h;
        Paper paper;
        const char *name;
    } SIZES[] = {{918, 1600, PAPER_RULED, "918 x 1600 ruled"},   {144, 2048, PAPER_GRID, "144 x 2048 grid"},
                 {2048, 144, PAPER_DOTS, "2048 x 144 dots"},     {1000, 1000, PAPER_PLAIN, "1000 x 1000 plain"},
                 {918, 1600, 0, "918 x 1600 cells of 17"},       {1280, 1152, 0, "1280 x 1152 cells of 8"},
                 {333, 777, 0, "333 x 777 cells of 4"},          {2048, 2048, 0, "2048 x 2048 cells of 256"}};
    static const int CELLS[] = {0, 0, 0, 0, 17, 8, 4, 256};
    for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++) {
        Page page = busyPage(CELLS[i] ? paperCells(CELLS[i]) : SIZES[i].paper, 200, 40);
        page.w = pageUnits(SIZES[i].w), page.h = pageUnits(SIZES[i].h);
        char name[80];
        snprintf(name, sizeof(name), "%s, whole page", SIZES[i].name);
        float whole = 512.0f / (float)(page.w > page.h ? page.w : page.h);
        tileAt(name, (InkView){0, 0, whole}, &page);
        snprintf(name, sizeof(name), "%s, 1080p", SIZES[i].name);
        tileAt(name, (InkView){page.w / 3.0f, page.h / 3.0f, 1920.0f / (float)page.w}, &page);
        snprintf(name, sizeof(name), "%s, 8x", SIZES[i].name);
        tileAt(name, (InkView){page.w / 2.0f + 0.5f, page.h / 2.0f + 0.25f, 8 * 1920.0f / (float)page.w}, &page);
        pageFree(&page);
    }
}

int main(void)
{
    if (!setup()) {
        printf("no OpenGL ES\n");
        return 1;
    }
    if (!inkTextInit(font_regular_ttf))
        g_failures++;
    tiles();
    texts();
    pixels();
    sizes();
    layers();
    brushes();
    addedToTile();
    screen();
    inkDrawExit();
    gfxGlTeardown();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
