// SPDX-License-Identifier: AGPL-3.0-or-later
// inkdraw.h by the CPU: the host previews and tests.
#ifndef KAI_GPU

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "gfx.h"
#include "inkcpu.h"
#include "inkdraw.h"

struct InkTile {
    uint32_t pixels[TILE_PIXELS * TILE_PIXELS];
};

static uint8_t *g_mask;  // As big as the screen: enough for a tile too.

bool inkDrawInit(void)
{
    if (!g_mask)
        g_mask = calloc((size_t)GFX_FB_WIDTH * GFX_FB_WIDTH, 1);
    return g_mask != NULL;
}

void inkDrawExit(void)
{
    free(g_mask);
    g_mask = NULL;
}

InkTile *inkTileNew(void)
{
    return malloc(sizeof(InkTile));
}

void inkTileFree(InkTile *t)
{
    free(t);
}

bool inkTileRender(InkTile *t, InkView view, const Page *page, int64_t from_item)
{
    if (!inkDrawInit())
        return false;
    InkTarget target = {t->pixels, TILE_PIXELS, TILE_PIXELS, TILE_PIXELS, g_mask};
    if (from_item <= 0) {
        inkCpuPage(&target, view, page);
        return true;
    }
    InkBox box = inkViewBox(view, TILE_PIXELS, TILE_PIXELS);
    for (int i = 0; i < page->item_count; i++) {
        const InkItem *item = &page->items[i];
        if (item->id >= from_item && pageShows(item) && inkBoxMeets(item->box, box))
            inkCpuStroke(&target, view, item->kind, item->color, item->points, item->count);
    }
    return true;
}

void inkTileShow(const InkTile *t, float x, float y, float w, float h)
{
    gfxDrawImageScaledFb(x, y, w, h, TILE_PIXELS, TILE_PIXELS, t->pixels);
}

void inkStrokeShow(InkView view, InkKind kind, uint32_t color, const InkPoint *points, int count)
{
    if (!inkDrawInit())
        return;
    int w = gfxFbWidth(), h = gfxFbHeight();
    InkBox box;
    inkCpuMask(g_mask, w, h, view, points, count, &box);
    if (box.x1 < box.x0)
        return;
    int bw = box.x1 - box.x0 + 1, bh = box.y1 - box.y0 + 1;
    uint32_t *under = malloc((size_t)bw * bh * sizeof(*under));
    uint8_t *mask = calloc((size_t)bw * bh, 1);
    if (under && mask) {
        // The stroke onto a copy of what's there, and the copy back: clipped as everything else.
        gfxSaveRectFb(box.x0, box.y0, bw, bh, under);
        InkTarget target = {under, bw, bh, bw, mask};
        inkCpuStroke(&target, (InkView){view.ox + (float)box.x0 / view.scale, view.oy + (float)box.y0 / view.scale,
                                        view.scale}, kind, color, points, count);
        gfxDrawImageFb(box.x0, box.y0, bw, bh, under);
    }
    free(under);
    free(mask);
    for (int y = box.y0; y <= box.y1; y++)
        memset(g_mask + (size_t)y * w + box.x0, 0, (size_t)bw);
}

bool inkTileRead(const InkTile *t, uint32_t *out)
{
    memcpy(out, t->pixels, sizeof(t->pixels));
    return true;
}

#endif
