// SPDX-License-Identifier: AGPL-3.0-or-later
#include "tiles.h"

#include <math.h>
#include <string.h>

typedef struct {
    int x0, y0, x1, y1;  // Tiles, x1 and y1 not included.
} TileRange;

void tilesInit(TileCache *c)
{
    memset(c, 0, sizeof(*c));
    c->max = TILES_MAX;
}

void tilesFree(TileCache *c)
{
    for (int i = 0; i < TILES_MAX; i++)
        if (c->slots[i].tile)
            inkTileFree(c->slots[i].tile);
    tilesInit(c);
}

void tilesForget(TileCache *c)
{
    for (int i = 0; i < TILES_MAX; i++)
        c->slots[i].valid = c->slots[i].stale = false;
}

static InkBox tileBox(const TileSlot *s)
{
    float side = TILE_PIXELS / s->scale;
    InkView v = {(float)s->tx * side, (float)s->ty * side, s->scale};
    return inkViewBox(v, TILE_PIXELS, TILE_PIXELS);
}

static InkView tileView(const TileSlot *s)
{
    float side = TILE_PIXELS / s->scale;
    return (InkView){(float)s->tx * side, (float)s->ty * side, s->scale};
}

void tilesStale(TileCache *c, InkBox box)
{
    for (int i = 0; i < TILES_MAX; i++) {
        TileSlot *s = &c->slots[i];
        if (s->valid && inkBoxMeets(tileBox(s), box))
            s->stale = true;
    }
}

void tilesAdd(TileCache *c, const Page *page, const InkItem *item)
{
    if (!pageOnTop(page, item)) {  // Under another layer's ink, or in one that isn't opaque: made again.
        tilesStale(c, item->box);
        return;
    }
    for (int i = 0; i < TILES_MAX; i++) {
        TileSlot *s = &c->slots[i];
        if (!s->valid || s->stale || !inkBoxMeets(tileBox(s), item->box))
            continue;
        if (s->scale != c->scale || !inkTileRender(s->tile, tileView(s), page, item->id))
            s->stale = true;  // Another zoom's: not worth drawing now.
    }
}

static TileSlot *findTile(TileCache *c, int tx, int ty)
{
    for (int i = 0; i < TILES_MAX; i++) {
        TileSlot *s = &c->slots[i];
        if (s->valid && s->scale == c->scale && s->tx == tx && s->ty == ty)
            return s;
    }
    return NULL;
}

// A slot for a new tile: one never used, or the one shown longest ago (not in this frame). NULL if there's none.
static TileSlot *takeSlot(TileCache *c)
{
    TileSlot *best = NULL;
    for (int i = 0; i < c->max; i++) {
        TileSlot *s = &c->slots[i];
        if (!s->valid) {
            best = s;
            if (s->tile)
                break;  // Its memory is already there.
        } else if (s->used != c->frame && (!best || (best->valid && s->used < best->used))) {
            best = s;
        }
    }
    if (best && !best->tile) {
        best->tile = inkTileNew();
        if (!best->tile) {  // No memory: make do with what there is.
            c->max = (int)(best - c->slots) > 0 ? (int)(best - c->slots) : 1;
            return NULL;
        }
    }
    if (best)
        best->valid = best->stale = false;
    return best;
}

// The tiles of the zoom in use that area shows of the page.
static TileRange shownTiles(const TileCache *c, const Page *page, InkView view, const float area[4])
{
    float side = TILE_PIXELS / c->scale;
    float x0 = fmaxf(view.ox + area[0] / view.scale, 0), y0 = fmaxf(view.oy + area[1] / view.scale, 0);
    float x1 = fminf(view.ox + area[2] / view.scale, (float)page->w);
    float y1 = fminf(view.oy + area[3] / view.scale, (float)page->h);
    if (x1 <= x0 || y1 <= y0)
        return (TileRange){0, 0, 0, 0};
    return (TileRange){(int)floorf(x0 / side), (int)floorf(y0 / side), (int)ceilf(x1 / side), (int)ceilf(y1 / side)};
}

static void showSlot(TileCache *c, TileSlot *s, InkView view)
{
    InkView t = tileView(s);
    float size = TILE_PIXELS / s->scale * view.scale;
    inkTileShow(s->tile, (t.ox - view.ox) * view.scale, (t.oy - view.oy) * view.scale, size, size);
    s->used = c->frame;
}

// The tiles of other zooms that meet the area, under the ones of this zoom.
static void showOthers(TileCache *c, InkView view, const float area[4])
{
    InkBox shown = {(int32_t)(view.ox + area[0] / view.scale), (int32_t)(view.oy + area[1] / view.scale),
                    (int32_t)(view.ox + area[2] / view.scale), (int32_t)(view.oy + area[3] / view.scale)};
    for (int i = 0; i < TILES_MAX; i++) {
        TileSlot *s = &c->slots[i];
        if (s->valid && s->scale != c->scale && inkBoxMeets(tileBox(s), shown))
            showSlot(c, s, view);
    }
}

// Makes the tiles shown that are missing or stale, while there's time. Returns how many are left.
static int makeTiles(TileCache *c, const Page *page, TileRange r, TileClock clock, uint64_t budget_ns)
{
    uint64_t start = clock();
    int left = 0;
    for (int ty = r.y0; ty < r.y1; ty++) {
        for (int tx = r.x0; tx < r.x1; tx++) {
            TileSlot *s = findTile(c, tx, ty);
            if (s && !s->stale)
                continue;
            if (c->rendered > 0 && clock() - start >= budget_ns) {
                left++;
                continue;
            }
            bool fresh = !s;
            s = fresh ? takeSlot(c) : s;
            if (!s) {
                left++;
                continue;
            }
            s->scale = c->scale, s->tx = tx, s->ty = ty;
            s->valid = inkTileRender(s->tile, tileView(s), page, 0);
            s->stale = false;
            s->used = c->frame;
            c->rendered++;
        }
    }
    return left;
}

void tilesShow(TileCache *c, const Page *page, InkView view, float detail, const float area[4], bool settled,
               TileClock clock, uint64_t budget_ns)
{
    c->frame++;
    c->rendered = 0;
    float wanted = view.scale * detail;
    if (c->scale == 0 || (settled && wanted != c->scale))
        c->scale = wanted;
    TileRange r = shownTiles(c, page, view, area);
    for (int ty = r.y0; ty < r.y1; ty++) {  // So they aren't taken for others.
        for (int tx = r.x0; tx < r.x1; tx++) {
            TileSlot *s = findTile(c, tx, ty);
            if (s)
                s->used = c->frame;
        }
    }
    c->missing = 0;
    // While zooming out the tiles in use could become hundreds: no new ones until it settles.
    if (settled)
        c->missing = makeTiles(c, page, r, clock, budget_ns);
    if (!settled || c->missing > 0)
        showOthers(c, view, area);
    for (int i = 0; i < TILES_MAX; i++) {
        TileSlot *s = &c->slots[i];
        if (s->valid && s->scale == c->scale && s->tx >= r.x0 && s->tx < r.x1 && s->ty >= r.y0 && s->ty < r.y1)
            showSlot(c, s, view);
    }
}
