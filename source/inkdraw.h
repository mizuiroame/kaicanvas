// SPDX-License-Identifier: AGPL-3.0-or-later
// Ink on the screen. Two backends, as gfx.h's: inkdraw_cpu.c (the host
// previews) and inkgl.c (the GPU, from the thread that has its context). Positions are
// framebuffer pixels (1920 x 1080), and a tile has TILE_PIXELS of the screen's own pixels.
#pragma once

#include "inkview.h"

#define TILE_PIXELS 512

typedef struct InkTile InkTile;

// False if the ink can't be drawn (the GPU refused what it needs).
bool inkDrawInit(void);
void inkDrawExit(void);

InkTile *inkTileNew(void);  // NULL if there's no memory.
void inkTileFree(InkTile *t);
// Draws the page's ink as view shows it, paper first; or, with from_item above 0, only the
// items from that id on, over what it has. False if it couldn't (the tile isn't valid then).
bool inkTileRender(InkTile *t, InkView view, const Page *page, int64_t from_item);
// Shows it over x, y, w, h, framebuffer pixels.
void inkTileShow(const InkTile *t, float x, float y, float w, float h);
// A stroke being drawn, right on the screen (view: to framebuffer pixels).
void inkStrokeShow(InkView view, InkKind kind, uint32_t color, const InkPoint *points, int count);
// An item (a stroke or a text) right on the screen, as inkStrokeShow: one being moved.
void inkItemShow(InkView view, const InkItem *item);
// The pixels of a tile, 0xAABBGGRR, top row first: for checks.
bool inkTileRead(const InkTile *t, uint32_t *out);
