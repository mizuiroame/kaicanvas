// SPDX-License-Identifier: AGPL-3.0-or-later
// The page on the screen, kept in tiles so that a frame draws a few pictures
// and not thousands of strokes. Tiles are made at the zoom in use; while it
// changes, the ones there are drawn scaled, and they're made again when it settles.
#pragma once

#include "inkdraw.h"

#define TILES_MAX 128  // 128 MB.

typedef struct {
    InkTile *tile;   // NULL: a free slot.
    float scale;     // Screen pixels per unit.
    int tx, ty;
    bool valid;      // It has a picture,
    bool stale;      // which isn't today's: to make again.
    unsigned used;   // The last frame that showed it.
} TileSlot;

typedef struct {
    TileSlot slots[TILES_MAX];
    float scale;     // The zoom tiles are made at now.
    unsigned frame;
    int max;         // Slots used at most: fewer after running out of memory.
    int rendered, missing;  // In the last frame: tiles made, and shown without their picture (or with an old one).
} TileCache;

typedef uint64_t (*TileClock)(void);  // Nanoseconds.

void tilesInit(TileCache *c);
void tilesFree(TileCache *c);
// Another page, or everything changed: all the tiles are forgotten (their memory is kept).
void tilesForget(TileCache *c);
// What's in box changed (erased, undone): its tiles are made again, shown as they were meanwhile.
void tilesStale(TileCache *c, InkBox box);
// An item was added on top: drawn onto the tiles that have its place.
void tilesAdd(TileCache *c, const Page *page, const InkItem *item);
// Shows the page: view is framebuffer pixels, detail the screen's pixels per framebuffer pixel, area (framebuffer
// pixels: x0, y0, x1, y1) what to fill. settled: the zoom isn't changing. Makes tiles for up to budget_ns (one at least).
void tilesShow(TileCache *c, const Page *page, InkView view, float detail, const float area[4], bool settled,
               TileClock clock, uint64_t budget_ns);
