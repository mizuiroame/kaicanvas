// SPDX-License-Identifier: AGPL-3.0-or-later
// The pen's brushes. Each is a vector stroke (points with a radius) whose
// coverage both renderers make the same way (inkcpu.c, inkgl.c): no raster
// brush, so a stroke still redraws sharp at any zoom, goes to a PDF as a path
// and is erased or cut as the others. The pencil's grain and the soft brush's
// edge are functions of the page's units, so they don't move with the zoom.
#pragma once
#include <stdbool.h>
#include "ink.h"

// Kept in settings.txt by number: new ones go last.
typedef enum { BRUSH_PEN, BRUSH_PENCIL, BRUSH_MARKER, BRUSH_SOFT, BRUSH_CALLIGRAPHY, BRUSH_COUNT } Brush;

#define BRUSH_GRAIN_UNITS 48.0f    // The pencil's grain: one bump about this wide (3/4 pt).
#define BRUSH_MARKER_ALPHA 0.75f   // A marker's ink over what's under it: crossings come out darker.
#define BRUSH_NIB_THIN 0.2f        // The calligraphy nib across its edge, of its width.

const char *brushName(Brush brush);  // In English, for T().
// The item kind a stroke of the brush is: calligraphy is a pen stroke (its nib is in its radii), so 0.2.0 reads it.
InkKind brushKind(Brush brush);
// Whether its strokes get thinner when fast: always the pencil's, never the marker's or the nib's.
bool brushSpeedWidth(Brush brush, bool setting);
// The calligraphy nib, at 45 degrees as a right hand holds it: each point's radius by the stroke's direction there
// (thinnest going up to the right, widest going down to the right).
void brushNib(InkPoint *points, int count);
// The pencil's grain at a place of the page (units): 0.45 to 1, what its coverage is multiplied by.
float brushGrain(float x, float y);
// A soft brush's coverage at distance d from the middle, reach its edge (where it's 0).
float brushSoft(float d, float reach);
