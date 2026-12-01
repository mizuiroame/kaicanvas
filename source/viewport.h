// SPDX-License-Identifier: AGPL-3.0-or-later
// Where the page is on the screen: zoom and position, in layout pixels
// (1280 x 720). Pure.
#pragma once

#include <stdbool.h>

#define VIEW_ZOOM_MIN 0.5f   // Of the zoom that fits the page in the area.
#define VIEW_ZOOM_MAX 16.0f

typedef struct {
    float area_x, area_y, area_w, area_h;  // Where the canvas is on the screen.
    float page_w, page_h;                  // Units.
    float scale;                           // Layout pixels per unit.
    float x, y;                            // The page's top left corner, layout pixels.
} Viewport;

// A page of page_w x page_h units in an area, fitted to it.
void viewportSet(Viewport *v, float area_x, float area_y, float area_w, float area_h, float page_w, float page_h);
void viewportFit(Viewport *v);
float viewportFitScale(const Viewport *v);
// 100 when it's as viewportFit leaves it.
int viewportPercent(const Viewport *v);
void viewportToPage(const Viewport *v, float sx, float sy, float *px, float *py);
void viewportToScreen(const Viewport *v, float px, float py, float *sx, float *sy);
void viewportPan(Viewport *v, float dx, float dy);
// Zooms by factor keeping what's at (cx, cy) there.
void viewportZoom(Viewport *v, float factor, float cx, float cy);
bool viewportInArea(const Viewport *v, float sx, float sy);
