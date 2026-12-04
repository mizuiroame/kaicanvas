// SPDX-License-Identifier: AGPL-3.0-or-later
// Layers (layers.c, page.c, store_data.c, app_layers.c, the renderers):
// their saved form never trusted, each change one operation that undo takes
// back, drawn bottom first with their opacity mixing a whole layer (so its own
// crossings don't show), saved as format 4 only when a page gets them.
#define _GNU_SOURCE
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "app.h"
#include "buttons.h"
#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "inkcpu.h"
#include "pdf.h"
#include "store.h"

#define FOLDER TMP_ROOT "/layers"
#define W 64
#define H 32

extern const char *g_preview_typed;

static void codec(void)
{
    Layers l;
    layersDefault(&l);
    CHECK(layersAreDefault(&l) && l.count == 1 && l.at[0].opacity == 100);
    CHECK(layersInsertAbove(&l, 0, 5) && l.count == 2 && l.at[1].id == 5 && !layersInsertAbove(&l, 0, 5));
    CHECK(layersInsertAbove(&l, -1, 7) && l.at[0].id == 7 && l.at[1].id == 0);  // At the bottom.
    snprintf(l.at[1].name, sizeof(l.at[1].name), "Tinta ñ");
    l.at[2].hidden = true, l.at[2].opacity = 40;
    uint8_t data[LAYERS_ENCODED_MAX];
    int n = layersEncode(&l, data);
    Layers back;
    CHECK(n > 0 && n <= LAYERS_ENCODED_MAX && layersDecode(data, n, &back) && !memcmp(&back, &l, sizeof(l)));
    CHECK(!layersDecode(data, n - 1, &back) && !layersDecode(data, 1, &back) && !layersDecode(NULL, 0, &back));
    uint8_t extra[LAYERS_ENCODED_MAX + 1];
    memcpy(extra, data, (size_t)n);
    extra[n] = 0;
    CHECK(!layersDecode(extra, n + 1, &back));  // Nothing may follow.
    static const struct {
        int at;
        uint8_t value;
    } BAD[] = {{0, 2}, {1, 0}, {1, 17}, {4, 101}, {5, 2}, {6, LAYER_NAME_MAX}};
    for (size_t i = 0; i < sizeof(BAD) / sizeof(BAD[0]); i++) {
        memcpy(extra, data, (size_t)n);
        extra[BAD[i].at] = BAD[i].value;
        CHECK(!layersDecode(extra, n, &back));
    }
    memcpy(extra, data, (size_t)n);
    extra[7] = extra[2], extra[8] = extra[3];  // The second's id as the first's.
    CHECK(!layersDecode(extra, n, &back));
    Layers full;
    layersDefault(&full);
    for (int i = 1; i < LAYERS_MAX; i++)
        CHECK(layersInsertAbove(&full, i - 1, i));
    CHECK(full.count == LAYERS_MAX && !layersInsertAbove(&full, 0, 99));
    n = layersEncode(&full, data);
    CHECK(layersDecode(data, n, &back) && back.count == LAYERS_MAX);
    CHECK(layersMove(&full, 0, 1) && full.at[1].id == 0 && !layersMove(&full, 0, -1) && !layersMove(&full, 15, 1));
    Layers one;
    layersDefault(&one);
    CHECK(!layersRemove(&one, 0) && layersRemove(&full, 3) && full.count == LAYERS_MAX - 1);
    char clean[8];
    layersCleanName("a\tb\x01\xC3\xB1\xFF" "cdefgh", clean, sizeof(clean));
    CHECK(!strcmp(clean, "ab\xC3\xB1" "cde"));
}

static InkItem itemOn(int64_t id, int32_t layer, int32_t x, int32_t y)
{
    InkItem item = strokeItem(id, 2);
    item.points[0] = (InkPoint){x, y, 400};
    item.points[1] = (InkPoint){x + 800, y, 400};
    item.box = inkBoxOf(item.points, 2);
    item.kind = INK_PEN;
    item.layer = layer;
    return item;
}

static void pageOps(void)
{
    Page p;
    pageInit(&p);
    p.w = 4000, p.h = 2000;
    CHECK(pageNewLayerId(&p) == 1 && pageActiveIndex(&p) == 0);
    CHECK(pageAdd(&p, itemOn(1, 0, 100, 100), 1));
    Layers after = p.layers;
    CHECK(layersInsertAbove(&after, 0, pageNewLayerId(&p)) && pageSetLayers(&p, &after, 2));
    CHECK(p.layers.count == 2 && p.active_layer == 0 && p.ops[1].kind == OP_LAYERS);
    p.active_layer = 1;
    CHECK(pageAdd(&p, itemOn(2, 1, 100, 100), 3));
    CHECK(pageDrawn(&p, &p.items[0]) && pageOnTop(&p, &p.items[1]) && !pageOnTop(&p, &p.items[0]));
    int64_t ids[4];
    CHECK(pageTouched(&p, 0, 0, 4000, 2000, 2000, ids, 4) == 1 && ids[0] == 2);  // Only the active layer's.
    after = p.layers;
    after.at[1].opacity = 50;
    CHECK(pageSetLayers(&p, &after, 4) && !pageOnTop(&p, &p.items[1]));
    after = p.layers;
    CHECK(layersRemove(&after, 1) && pageSetLayers(&p, &after, 5));
    CHECK(p.active_layer == 0 && !pageDrawn(&p, &p.items[1]) && pageShows(&p.items[1]));
    CHECK(pageNewLayerId(&p) == 2);  // Above the removed layer's items: they never come back on a new one.
    InkBox box;
    CHECK(pageUndo(&p, &box) && p.layers.count == 2 && box.x1 == 4000 && pageDrawn(&p, &p.items[1]));
    CHECK(pageUndo(&p, &box) && p.layers.at[1].opacity == 100 && pageRedo(&p, &box) && p.layers.at[1].opacity == 50);
    CHECK(pageUndo(&p, &box) && pageUndo(&p, &box) && pageUndo(&p, &box) && p.layers.count == 1);
    CHECK(p.active_layer == 0);  // Its layer gone: the top one.
    after = p.layers;
    after.at[0].hidden = true;
    CHECK(pageSetLayers(&p, &after, 6) && p.op_count == 2 && !pageDrawn(&p, &p.items[0]));  // Redo forgotten.
    pageFree(&p);
}

static uint32_t g_pixels[W * H];
static uint8_t g_mask[W * H];

static uint32_t at(int x, int y)
{
    uint32_t v = g_pixels[y * W + x];  // 0xAABBGGRR, as 0xRRGGBB.
    return (v & 0xFF) << 16 | (v & 0xFF00) | (v >> 16 & 0xFF);
}

static void drawn(const Page *p)
{
    InkTarget t = {g_pixels, W, H, W, g_mask};
    inkCpuPage(&t, (InkView){0, 0, 1.0f / 64}, p);
}

// A black bar on layer 0, two crossing red bars on layer 1 over it.
static void render(void)
{
    Page p;
    pageInit(&p);
    p.w = W * 64, p.h = H * 64;
    CHECK(layersInsertAbove(&p.layers, 0, 1));
    InkItem a = itemOn(1, 1, 0, 1024), b = itemOn(2, 1, 0, 1024), under = itemOn(3, 0, 0, 1024);
    a.color = b.color = 0xFF0000;
    under.color = 0x000000;
    b.points[0].x = 640, b.points[1].x = 1600;
    a.box = inkBoxOf(a.points, 2), b.box = inkBoxOf(b.points, 2);
    CHECK(pageAdd(&p, a, 1) && pageAdd(&p, b, 2) && pageAdd(&p, under, 3));
    drawn(&p);
    CHECK(at(12, 16) == 0xFF0000 && at(40, 16) == 0xFFFFFF);  // The black bar's after them, but under them.
    p.layers.at[1].opacity = 50;
    drawn(&p);
    unsigned a50 = inkLayerAlpha(50), red = (0 * (255 - a50) + 255 * a50 + 127) / 255;
    CHECK(at(12, 16) == red << 16 && at(5, 16) == at(12, 16));  // The crossing as dark as the rest.
    p.layers.at[1].hidden = true;
    drawn(&p);
    CHECK(at(12, 16) == 0 && at(20, 16) == 0xFFFFFF);
    p.layers.at[0].hidden = true;
    drawn(&p);
    CHECK(at(12, 16) == 0xFFFFFF);
    pageFree(&p);
}

static void stored(void)
{
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    const char *path = FOLDER "/l.kcv";
    StoreError error;
    Store *s = storeCreate(path, "Layers", SIZE_SCREEN, PAPER_PLAIN, 1, &error);
    NotebookInfo info;
    CHECK(s && storeLoadInfo(s, &info));
    int64_t page = info.pages[0].id;
    InkItem first = itemOn(1, 0, 100, 100);
    CHECK(storeBegin(s) && storeAdd(s, page, &first, 1) && storeCommit(s) && storeFormat(s) == 1);
    Layers before, after;
    layersDefault(&before);
    after = before;
    CHECK(layersInsertAbove(&after, 0, 1));
    after.at[1].opacity = 30;
    snprintf(after.at[1].name, sizeof(after.at[1].name), "Sombras");
    InkItem second = itemOn(2, 1, 200, 200);
    CHECK(storeBegin(s) && storeSetLayers(s, page, &before, &after, 2) && storeAdd(s, page, &second, 3) &&
          storeCommit(s) && storeFormat(s) == 4);
    inkItemFree(&first);
    inkItemFree(&second);
    Page p;
    CHECK(storeLoadPage(s, page, &p) && p.layers.count == 2 && !strcmp(p.layers.at[1].name, "Sombras"));
    CHECK(p.items[1].layer == 1 && p.items[0].layer == 0 && p.active_layer == 1 && p.ops[1].kind == OP_LAYERS);
    CHECK(p.ops[1].layers_after && p.ops[1].layers_after->at[1].opacity == 30);
    pageFree(&p);
    CHECK(storeBegin(s) && storeUndo(s, page, 3) && storeUndo(s, page, 2) && storeCommit(s));
    CHECK(storeLoadPage(s, page, &p) && layersAreDefault(&p.layers) && p.op_position == 1);
    pageFree(&p);
    CHECK(storeBegin(s) && storeRedo(s, page, 2) && storeCommit(s));
    CHECK(storeLoadPage(s, page, &p) && p.layers.count == 2);
    pageFree(&p);
    notebookInfoFree(&info);
    storeClose(s);
    // A newer one's notebook is refused; damaged layers are caught.
    s = storeOpen(path, true, &error);
    CHECK(s && storeFormat(s) == 4);
    storeClose(s);
}

static App g_app;
static uint64_t g_now = 1000000000ull;

static bool settled(void)
{
    for (int i = 0; i < 3000 && (saverState() != SAVER_ALL_SAVED || !canvasReady(&g_app)); i++) {
        struct timespec t = {0, 2000000};
        nanosleep(&t, NULL);
        g_now += 16666667;
        PadInput none = {.seconds = 1.0f / 60};
        appHandlePad(&g_app, &none, g_now);
        appUpdate(&g_app, g_now);
    }
    return saverState() == SAVER_ALL_SAVED && canvasReady(&g_app);
}

static void drag(float x0, float y0, float x1, float y1)
{
    float sx, sy;
    viewportToScreen(&g_app.canvas.view, x0, y0, &sx, &sy);
    drawBegin(&g_app, sx, sy, DRAW_BY_FINGER);
    for (int i = 1; i <= 8; i++) {
        viewportToScreen(&g_app.canvas.view, x0 + (x1 - x0) * (float)i / 8, y0 + (y1 - y0) * (float)i / 8, &sx, &sy);
        drawMove(&g_app, sx, sy);
    }
    drawEnd(&g_app);
}

static int rowOf(const char *label)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(&g_app, rows);
    for (int i = 0; i < n; i++)
        if (!strcmp(rows[i].label, label))
            return i;
    return -1;
}

static const InkItem *last(void)
{
    const Page *p = &g_app.canvas.page;
    return p->item_count ? &p->items[p->item_count - 1] : NULL;
}

static void inPanel(void)
{
    appOpenMenu(&g_app);
    appMenuChosen(&g_app, MENU_LAYERS);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_layers && rowOf("Layer") == 0 && rowOf("Delete this layer") < 0);
    appPanelActivate(&g_app, rowOf("New layer"), 0);
    const Page *p = &g_app.canvas.page;
    CHECK(p->layers.count == 2 && p->active_layer == 1 && rowOf("Move it down") > 0 && rowOf("Move it up") < 0);
    appPanelActivate(&g_app, rowOf("Opacity"), -1);
    CHECK(p->layers.at[1].opacity == 90);
    g_preview_typed = "Colour";
    appPanelActivate(&g_app, rowOf("Name"), 0);
    CHECK(!strcmp(p->layers.at[1].name, "Colour"));
    appPanelActivate(&g_app, rowOf("Layer"), -1);
    CHECK(p->active_layer == 0);
    appPanelActivate(&g_app, rowOf("Layer"), 1);
    appPanelBack(&g_app);  // From the + menu: back to it, on Layers.
    CHECK(g_app.panel == PANEL_MENU && g_app.menu_page == MENU_TOP && !g_app.tools_layers);
    g_app.panel = PANEL_NONE;
    appOpenPanel(&g_app, PANEL_TOOLS);  // The tool's panel has no layers now: the strip has them.
    CHECK(!g_app.tools_layers && rowOf("Layers") < 0);
    g_app.panel = PANEL_NONE;
    HitRegion chip = {.kind = HIT_LAYER, .arg = LAYER_HIT_PANEL};
    appTapped(&g_app, &chip);
    CHECK(g_app.panel == PANEL_TOOLS && g_app.tools_layers);
    appPanelBack(&g_app);  // From the strip: it closes.
    CHECK(g_app.panel == PANEL_NONE);
}

static void drawing(void)
{
    g_app.prefs.tool = TOOL_PEN;
    drag(INK_PT(100), INK_PT(100), INK_PT(300), INK_PT(100));
    CHECK(last() && last()->layer == 1 && settled());
    canvasLayerToggle(&g_app);
    int count = g_app.canvas.page.item_count;
    drag(INK_PT(100), INK_PT(200), INK_PT(300), INK_PT(200));
    CHECK(g_app.canvas.page.item_count == count);  // Hidden: not drawn on.
    canvasUndo(&g_app);
    CHECK(!canvasLayerHidden(&g_app));
    g_app.prefs.tool = TOOL_ERASER;
    canvasLayerChoose(&g_app, -1);
    drag(INK_PT(100), INK_PT(100), INK_PT(300), INK_PT(100));
    CHECK(pageShows(last()));  // The eraser on layer 0: the stroke on 1 stays.
    canvasLayerChoose(&g_app, 1);
    canvasLayerMove(&g_app, -1);
    CHECK(g_app.canvas.page.layers.at[0].id == 1);
    canvasLayerDelete(&g_app);
    CHECK(g_app.canvas.page.layers.count == 1 && !pageDrawn(&g_app.canvas.page, last()));
    canvasUndo(&g_app);
    CHECK(g_app.canvas.page.layers.count == 2 && pageDrawn(&g_app.canvas.page, last()) && settled());
    for (int i = 2; i < LAYERS_MAX; i++)
        canvasLayerNew(&g_app);
    int64_t ops = g_app.canvas.info.next_op;
    canvasLayerNew(&g_app);
    CHECK(g_app.canvas.page.layers.count == LAYERS_MAX && g_app.canvas.info.next_op == ops);  // 16 at most.
    for (int i = 2; i < LAYERS_MAX; i++)
        canvasUndo(&g_app);
    CHECK(g_app.canvas.page.layers.count == 2 && settled());
}

static void zlPress(uint64_t button)
{
    PadInput pad = {.pressed = button, .held = button | HidNpadButton_ZL, .seconds = 1.0f / 60};
    g_now += 16666667;
    appHandlePad(&g_app, &pad, g_now);
}

// One press or tap each: ZL with the d-pad, and the strip's layer buttons. Each change is one undo.
static void quick(void)
{
    Page *p = &g_app.canvas.page;
    int count = p->layers.count;
    int32_t was = p->active_layer;
    zlPress(HidNpadButton_Right);
    CHECK(p->layers.count == count + 1 && p->active_layer != was);
    int32_t added = p->active_layer;
    zlPress(HidNpadButton_Down);
    CHECK(p->active_layer != added);
    zlPress(HidNpadButton_Up);
    CHECK(p->active_layer == added && g_app.zl_held);
    zlPress(HidNpadButton_Left);
    CHECK(canvasLayerHidden(&g_app));
    HitRegion tap = {.kind = HIT_LAYER, .arg = LAYER_HIT_SHOWN};
    appTapped(&g_app, &tap);
    CHECK(!canvasLayerHidden(&g_app));
    tap.arg = LAYER_HIT_DOWN;
    appTapped(&g_app, &tap);
    CHECK(p->active_layer != added);
    tap.arg = LAYER_HIT_UP;
    appTapped(&g_app, &tap);
    CHECK(p->active_layer == added);
    tap.arg = LAYER_HIT_NEW;
    appTapped(&g_app, &tap);
    CHECK(p->layers.count == count + 2);
    for (int i = 0; i < 4; i++)
        canvasUndo(&g_app);
    CHECK(p->layers.count == count && settled());
    p->active_layer = was;
}

// What the app saved opens as it was; a PDF has the faded layer as a group.
static void reopened(const char *name)
{
    char path[600];
    snprintf(path, sizeof(path), "%s/%s.kcv", g_app.notebooks, name);
    StoreError error;
    Store *s = storeOpen(path, true, &error);
    NotebookInfo info;
    Page p;
    CHECK(s && storeFormat(s) == 4 && storeLoadInfo(s, &info) && storeLoadPage(s, info.pages[0].id, &p));
    if (!s)
        return;
    CHECK(p.layers.count == 2 && p.layers.at[0].id == 1 && !strcmp(p.layers.at[0].name, "Colour"));
    CHECK(p.layers.at[0].opacity == 90);
    const char *pdf = FOLDER "/l.pdf";
    PdfDoc *d = pdfBegin(pdf, "Layers");
    CHECK(d && pdfAddPage(d, &p) && pdfEnd(d));
    size_t size = 0;
    char *bytes = fileRead(pdf, 1 << 24, &size);
    CHECK(bytes && memmem(bytes, size, "/Group << /S /Transparency >>", 29) && memmem(bytes, size, "/ca 0.90", 8));
    free(bytes);
    pageFree(&p);
    notebookInfoFree(&info);
    storeClose(s);
}

static void inApp(void)
{
    cutClean(FOLDER);
    CHECK(appInit(&g_app, FOLDER));
    appOpenPanel(&g_app, PANEL_NEW);
    appNewNotebook(&g_app);
    g_app.panel = PANEL_NONE;
    CHECK(settled());
    inPanel();
    drawing();
    quick();
    char name[LIBRARY_NAME_MAX];
    snprintf(name, sizeof(name), "%s", g_app.canvas.name);
    CHECK(settled() && appFree(&g_app));
    reopened(name);
}

void testLayers(void)
{
    codec();
    pageOps();
    render();
    stored();
    inApp();
}
