// SPDX-License-Identifier: AGPL-3.0-or-later
// What a frame was doing, for measure.h. Nothing at all unless it's on.
#include "app.h"
#include "gfx.h"
#include "measure.h"

#define TILE_KB (TILE_PIXELS * TILE_PIXELS * 4 / 1024)

static int tilesKept(const TileCache *c)
{
    int n = 0;
    for (int i = 0; i < TILES_MAX; i++)
        n += c->slots[i].tile != NULL;
    return n;
}

void appMeasure(App *app, uint64_t between_us, uint64_t work_us)
{
    static float last_x, last_y, last_scale;
    const Canvas *c = &app->canvas;
    if (!measureOn() || !canvasReady(app) || app->panel != PANEL_NONE)
        return;
    bool moved = c->view.x != last_x || c->view.y != last_y || c->view.scale != last_scale || c->zooming;
    last_x = c->view.x, last_y = c->view.y, last_scale = c->view.scale;
    int kept = tilesKept(&c->tiles);
    measureFrame(&(MeasureFrame){
        .strokes = pageShown(&c->page),
        .doing = c->stroke == STROKE_INK || c->stroke == STROKE_ERASING ? 1 : moved ? 2 : 0,
        .height = (int)(gfxDetail() * GFX_FB_HEIGHT + 0.5f),
        .between_us = between_us, .work_us = work_us,
        .tiles_made = c->tiles.rendered, .tiles_missing = c->tiles.missing,
        .tiles_kept = kept, .tiles_kb = kept * TILE_KB,
    });
}
