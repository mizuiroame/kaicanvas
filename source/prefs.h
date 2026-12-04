// SPDX-License-Identifier: AGPL-3.0-or-later
// What's chosen in Settings, kept in settings.txt (key = value lines).
#pragma once

#include <stdbool.h>

#include "background.h"
#include "inktools.h"
#include "languages.h"
#include "page.h"

#define PREFS_SMOOTHING_STEPS 5  // 0, 25, 50, 75, 100 %.
#define PREFS_SPEED_STEPS 5      // The stick cursor's.
#define PREFS_HAND_STEPS 4       // The hand's zone: none, or a share of the screen.

typedef struct {
    // A new notebook's (the New notebook panel's last).
    int new_w, new_h;  // Units (pagesize.h's limits).
    bool new_keep;     // Keep the proportion.
    Paper new_paper;
    bool sort_by_name;
    // Drawing.
    int smoothing;       // 0 to PREFS_SMOOTHING_STEPS - 1.
    bool speed_width;
    int hand_zone;       // 0 to PREFS_HAND_STEPS - 1.
    bool finger_pans;
    int cursor_speed;    // 0 to PREFS_SPEED_STEPS - 1.
    bool mouse;          // The Joy-Con as a mouse.
    int mouse_speed;     // 0 to PREFS_SPEED_STEPS - 1.
    // Display.
    char language[LANGUAGE_ID_MAX];
    int accent;
    char background[BACKGROUND_NAME_MAX];
    int background_blur;
    bool clock_24h;
    bool toolbar_right;
    bool canvas_help;    // The help line under the canvas.
    // Updates (Settings > About).
    bool update_check;         // Look for a new version once a day.
    long long update_checked;  // When it last looked (seconds since 1970), 0 never.
    char update_tag[32];       // The newer version it found ("v0.2.0"), "" none.
    // What the pen was left as.
    int tool, pen_color, marker_color, pen_width, marker_width, eraser_width;
    int text_color, text_size;
    int shape;  // ShapeKind (shape.h).
    bool eraser_cuts;  // Erases only where it passes, not whole strokes.
    int brush;     // The pen's (brush.h).
    int symmetry;  // Symmetry (symmetry.h).
    bool guides_hidden;  // The paper's lines, grid or dots, while drawing.
    bool export_guides;  // In pictures and PDFs.
    int pen_custom[TOOL_COLORS], marker_custom[TOOL_COLORS];  // As toolSetCustom: 0, the original.
} Prefs;

void prefsDefaults(Prefs *p);
// Values missing or out of range stay as they are. False if the file is there but can't be read.
bool prefsLoad(Prefs *p, const char *file);
bool prefsSave(const Prefs *p, const char *file);
