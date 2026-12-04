// SPDX-License-Identifier: AGPL-3.0-or-later
// The pictures of docs/screenshots (KAICANVAS_DEMO=1): made-up notes, in English.
#include <math.h>
#include <stdio.h>

#include "buttons.h"
#include "previewkit.h"

// A letter's pen strokes: points in a 10 x 14 box, '-' between strokes ("x,y x,y - x,y ...").
static float letter(const char *path, float x, float y, float size)
{
    float px = 0, py = 0, widest = 0;
    bool down = false;
    for (const char *p = path; *p;) {
        float lx, ly;
        int used = 0;
        if (*p == '-' || sscanf(p, "%f,%f%n", &lx, &ly, &used) != 2) {
            if (down)
                liftFinger();
            down = false;
            p++;
            continue;
        }
        widest = fmaxf(widest, lx);
        float tx = x + lx * size, ty = y + ly * size;
        for (int i = 1; i <= 8; i++) {
            float t = down ? (float)i / 8 : 1;
            touchAt(1, px + (tx - px) * t, py + (ty - py) * t, 0, 0);
        }
        px = tx, py = ty;
        down = true;
        p += used + (p[used] == ' ');
    }
    liftFinger();
    return x + (widest + 3) * size;
}

static void formula(float x, float y, float size)
{
    static const char *const LETTERS[] = {
        "0,5 1,9 3,11 5,10 7,5 - 7,5 6,12 4,16 1,16", "0,8 7,8 - 0,11 7,11", "0,14 4,0 8,14 - 1.5,9 6.5,9", "",
        "6,6 4,5 1,6 1,8 4,9 6,11 5,13 3,14 0,13", "1,6 1,14 - 1,2 1.3,2.3", "0,6 0,14 - 0,9 2,6 5,6 6,8 6,14", "",
        "3,0 0,4 0,11 3,15", "0,0 0,14 - 6,6 0,10 6,14", "0,6 6,14 - 6,6 0,14", "0,0 3,4 3,11 0,15",
    };
    for (size_t i = 0; i < sizeof(LETTERS) / sizeof(LETTERS[0]); i++)
        x = LETTERS[i][0] ? letter(LETTERS[i], x, y, size) : x + 6 * size;
}

// The pictures of docs/screenshots: a page of made-up notes, in English.
void demoScenes(void)
{
    pageDimensions(SIZE_SCREEN, &g_app.prefs.new_w, &g_app.prefs.new_h);
    g_app.prefs.new_paper = PAPER_GRID;
    newNotebook("Waves");
    canvasSetTool(&g_app, TOOL_PEN);
    g_app.prefs.pen_width = 4;
    g_app.prefs.pen_color = 0;
    fingerStroke(230, 560, 230, 250, 0);
    fingerStroke(210, 420, 1130, 420, 0);
    letter("0,4 4,0 8,4", 222, 246, 2);
    letter("0,0 4,4 0,8", 1124, 412, 2);
    formula(290, 110, 3.2f);
    g_app.prefs.pen_color = 1;
    for (int i = 0; i <= 300; i++)
        touchAt(1, 230 + (float)i * 2.9f, 420 - 100 * sinf((float)i / 300 * 18.85f), 0, 0);
    liftFinger();
    g_app.prefs.pen_color = 2;
    for (int i = 0; i <= 300; i++)
        touchAt(1, 230 + (float)i * 2.9f, 420 - 60 * expf(-(float)i / 150) * cosf((float)i / 300 * 37.7f), 0, 0);
    liftFinger();
    g_app.prefs.pen_color = 3;
    fingerStroke(375, 570, 665, 570, 0);
    letter("4,0 0,4 4,8", 372, 562, 2);
    letter("0,0 4,4 0,8", 660, 562, 2);
    letter("4,0 0,14 - 2,6 6,6 - 2,6 7,14", 505, 585, 2);
    canvasSetTool(&g_app, TOOL_MARKER);
    g_app.prefs.marker_color = 0;
    g_app.prefs.marker_width = 5;
    fingerStroke(280, 140, 700, 140, 0);
    g_app.prefs.marker_color = 2;
    fingerStroke(380, 320, 380, 520, 0);
    canvasSetTool(&g_app, TOOL_PEN);
    settle();
    shot("80-demo-canvas");
    press(HidNpadButton_Minus);
    shot("81-demo-tools");
    press(HidNpadButton_B);
    press(HidNpadButton_B);
    settle();
    static const char *const TITLES[] = {"Linear algebra", "Sketches", "Shopping", "Lab diary", "Ideas", "Map"};
    for (int i = 0; i < 6; i++) {
        pageDimensions((PageSize)(i % SIZE_COUNT), &g_app.prefs.new_w, &g_app.prefs.new_h);
        g_app.prefs.new_paper = (Paper)((i + 1) % PAPER_COUNT);
        newNotebook(TITLES[i]);
        float middle = g_app.canvas.view.area_x + g_app.canvas.view.area_w / 2;
        g_app.prefs.pen_color = i;
        formula(middle - 140, 140 + (float)(i % 3) * 60, 1.5f);
        for (int k = 0; k < 4; k++)
            fingerStroke(middle - 150, 300 + (float)k * 60, middle + 120 - (float)(k * i * 9), 305 + (float)k * 60, 6 + (float)i * 3);
        press(HidNpadButton_B);
        settle();
    }
    shot("82-demo-library");
}
