// SPDX-License-Identifier: AGPL-3.0-or-later
// The panels in rows, drawn as KaiPlayer's Settings (760 wide, a Back pill on
// the pages, values in the accent with arrows), the About page, and the lists to choose from.
#include <stdio.h>
#include <string.h>

#include "fitcheck.h"
#include "font.h"
#include "gfx.h"
#include "lang.h"
#include "ui.h"
#include "ui_brand.h"
#include "ui_common.h"

#define PANEL_RADIUS 22
#define PANEL_W 760
#define ROW_H 48
#define ROWS_TOP 84
#define HELP_LINE_H 22
#define ABOUT_BRAND_H 64
#define ABOUT_ICON 84
#define PICK_ROWS 9
#define PICK_W 640

// About's paragraphs from y down; returns where they end. Measures only, without draw.
static int drawAboutText(int x, int y, int w, bool draw)
{
    const char *paragraphs[] = {
        T("Notes and drawing for Switch 2 homebrew, by Mizuiro. Free software under the GNU AGPL 3.0, without "
          "warranty. Its source: github.com/mizuiroame/kaicanvas"),
        T("Strokes are smoothed as perfect-freehand does (Stephen Ruiz, MIT). Notebooks: SQLite (public domain). "
          "Pictures and letters: stb_image and stb_truetype (public domain)."),
        T("Text: Noto Sans (SIL OFL 1.1) and the console's fonts. Pictures saved with zlib. The update check: curl "
          "and Jansson (MIT). Also libnx, libounce (ISC) and Mesa (MIT)."),
        T("Not affiliated with Nintendo. Your notebooks never leave the console: the only thing sent is one question "
          "to GitHub, at most once a day, about the latest version, which About can turn off. Keep copies of your "
          "notebooks on a PC."),
    };
    for (size_t p = 0; p < sizeof(paragraphs) / sizeof(paragraphs[0]); p++) {
        char lines[6][160];
        int n = uiWrapLines(FONT_REGULAR, 17, paragraphs[p], w, lines, 6);
        for (int i = 0; i < n; i++, y += 25)
            if (draw)
                fontDraw(FONT_REGULAR, 17, x, y, lines[i], p == 0 ? COLOR_TEXT : COLOR_DIM);
        y += 12;
    }
    return y;
}

static void drawAbout(int x, int y, int w, int h)
{
    uiDrawAppIcon(x + 32, y + ROWS_TOP, ABOUT_ICON);
    fontDraw(FONT_BOLD, 30, x + 32 + ABOUT_ICON + 22, y + 92, "KaiCanvas", COLOR_TEXT);
    fontDraw(FONT_REGULAR, 18, x + 32 + ABOUT_ICON + 22, y + 134, KAICANVAS_VERSION, COLOR_DIM);
    drawAboutText(x + 32, y + ROWS_TOP + ABOUT_ICON + 20, w - 64, true);
    uiDrawBrandRight(x + w - 32, y + h - 20 - ABOUT_BRAND_H, ABOUT_BRAND_H);
}

// A value with an arrow at each side. From its middle to the right a tap steps it forward, and the rest of the row back.
static void drawStep(int i, const char *shown, int vw, int x, int ry, int w)
{
    int right = x + w - 34, mid = ry + (ROW_H - 4) / 2, half = right - 22 - vw / 2 - (x + 14);
    gfxFillTriangleRight(right - 10, mid - 8, 10, 16, COLOR_DIM);
    gfxSetClip(right - 22 - vw, ry, vw, ROW_H);
    fontDrawMiddle(FONT_BOLD, 20, right - 22 - vw, (float)mid, shown, COLOR_ACCENT);
    gfxResetClip();
    gfxFillTriangleLeft(right - 42 - vw, mid - 8, 10, 16, COLOR_DIM);
    uiHitAdd(x + 14, ry, half, ROW_H - 4, HIT_ROW_STEP, i * 2);
    uiHitAdd(x + 14 + half, ry, w - 28 - half, ROW_H - 4, HIT_ROW_STEP, i * 2 + 1);
}

// A number: the arrows step it, a tap anywhere else in the row types it.
static void drawNumber(int i, const char *shown, int vw, int x, int ry, int w)
{
    int right = x + w - 34, mid = ry + (ROW_H - 4) / 2;
    uiHitAdd(x + 14, ry, w - 28, ROW_H - 4, HIT_ROW, i);
    gfxFillTriangleRight(right - 10, mid - 8, 10, 16, COLOR_DIM);
    gfxSetClip(right - 22 - vw, ry, vw, ROW_H);
    fontDrawMiddle(FONT_BOLD, 20, right - 22 - vw, (float)mid, shown, COLOR_ACCENT);
    gfxResetClip();
    gfxFillTriangleLeft(right - 42 - vw, mid - 8, 10, 16, COLOR_DIM);
    uiHitAdd(right - 64 - vw, ry, 40, ROW_H - 4, HIT_ROW_STEP, i * 2);
    uiHitAdd(right - 20, ry, 34, ROW_H - 4, HIT_ROW_STEP, i * 2 + 1);
}

static void drawRow(const PanelRow *r, int i, bool on, int x, int y, int w)
{
    int ry = y + ROWS_TOP + i * ROW_H;
    if (on)
        uiRowHighlight(x + 14, ry, w - 28, ROW_H - 4);
    float mid = ry + (ROW_H - 4) / 2.0f;
    int label_w = fontDrawMiddle(on ? FONT_BOLD : FONT_REGULAR, 21, x + 32, mid, T(r->label), COLOR_TEXT);
    int right = x + w - 34;
    const char *shown = r->value_is_name ? T(r->value) : r->value;
    int room = right - 60 - (x + 32 + label_w), vw = fontTextWidth(FONT_BOLD, 20, shown);
    if (vw > room && r->kind == ROW_STEP)
        fitNote(shown);  // Cut at its side, without an ellipsis.
    vw = vw > room ? room : vw;
    if (r->kind == ROW_STEP) {
        drawStep(i, shown, vw, x, ry, w);
        return;
    }
    if (r->kind == ROW_NUMBER) {
        drawNumber(i, shown, vw, x, ry, w);
        return;
    }
    int arrow = r->kind == ROW_OPEN ? 22 : 0;
    if (shown[0])
        fontDrawClipped(FONT_BOLD, 20, right - arrow - vw, (int)mid - 12, vw + 1, shown,
                        r->kind == ROW_INFO ? COLOR_DIM : COLOR_TEXT);
    if (arrow)
        gfxFillTriangleRight(right - 10, (int)mid - 8, 10, 16, on ? COLOR_TEXT : COLOR_DIM);
    uiHitAdd(x + 14, ry, w - 28, ROW_H - 4, HIT_ROW, i);
}

// The chosen row's help under the rows, or Settings' own line.
static void drawRowHelp(const App *app, const PanelRow *rows, int n, int cursor, int x, int y, int w, int h)
{
    if (cursor < n && rows[cursor].help) {
        char lines[3][160];
        int nl = uiWrapLines(FONT_REGULAR, 16, T(rows[cursor].help), w - 64, lines, 3);
        for (int i = 0; i < nl; i++)
            fontDraw(FONT_REGULAR, 16, x + 32, y + ROWS_TOP + n * ROW_H + 10 + i * HELP_LINE_H, lines[i], COLOR_DIM);
    }
    if (app->panel == PANEL_SETTINGS && app->settings_page == SET_MAIN)
        fontDrawClipped(FONT_REGULAR, 16, x + 32, y + h - 40, w - 64, T("Open source (AGPL 3.0)  \xC2\xB7  by Mizuiro"),
                        COLOR_FAINT);
}

static bool hasParent(const App *app)
{
    bool tools_page = app->tools_symmetry || app->tools_layers || app->tools_paper;
    return (app->panel == PANEL_SETTINGS && app->settings_page != SET_MAIN) ||
           (app->panel == PANEL_TOOLS && tools_page && app->tools_from != FROM_NONE);
}

static const char *rowsHelp(const App *app, bool about, bool number)
{
    bool main_page = app->panel == PANEL_SETTINGS && app->settings_page == SET_MAIN;
    if (about)
        return T("[B] Back");
    if (main_page)
        return T("[A] Open  [B] Close");
    if (app->panel == PANEL_OPTIONS)
        return T("[A] Choose  [B] Close");
    if (number)
        return hasParent(app) ? T("[<>] Change  [A] Type  [B] Back") : T("[<>] Change  [A] Type  [B] Close");
    if (hasParent(app))
        return T("[<>] Change  [A] Choose  [B] Back");
    return T("[<>] Change  [A] Choose  [B] Close");
}

void uiDrawRowsPanel(App *app)
{
    uiDim();
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(app, rows), cursor = *appPanelCursor(app);
    bool about = app->panel == PANEL_SETTINGS && app->settings_page == SET_CREDITS;
    bool main_page = app->panel == PANEL_SETTINGS && app->settings_page == SET_MAIN;
    bool has_help = app->panel == PANEL_SETTINGS || app->panel == PANEL_OPTIONS || app->panel == PANEL_NEW;
    int w = PANEL_W, h = ROWS_TOP + n * ROW_H + (has_help ? 76 : 24) + (main_page ? 30 : 0);
    if (about)
        h = ROWS_TOP + ABOUT_ICON + 20 + drawAboutText(0, 0, w - 64, false) + ABOUT_BRAND_H + 32;
    int x = (GFX_WIDTH - w) / 2, y = (GFX_HEIGHT - h) / 2;
    gfxFillRoundRect(x, y, w, h, PANEL_RADIUS, COLOR_SURFACE);
    uiHitAdd(x, y, w, h, HIT_ROW, -1);
    int tx = x + 28;
    if (hasParent(app))
        tx += uiDrawPanelBack(x, y);
    fontDrawClipped(FONT_BOLD, 22, tx, y + 27, x + w - 28 - tx, appPanelTitle(app), COLOR_TEXT);
    if (about)
        drawAbout(x, y, w, h);
    for (int i = 0; i < n; i++)
        drawRow(&rows[i], i, i == cursor, x, y, w);
    drawRowHelp(app, rows, n, cursor, x, y, w, h);
    uiDrawFooter(rowsHelp(app, about, cursor < n && rows[cursor].kind == ROW_NUMBER));
}

void uiDrawPick(App *app)
{
    uiDim();
    static const char *const TITLES[] = {N_("Language"), N_("Background")};
    int rows = app->pick_count < PICK_ROWS ? app->pick_count : PICK_ROWS;
    rows = rows < 1 ? 1 : rows;
    int w = PICK_W, h = 80 + rows * 50 + 24, x = (GFX_WIDTH - w) / 2, y = (GFX_HEIGHT - h) / 2;
    gfxFillRoundRect(x, y, w, h, PANEL_RADIUS, COLOR_SURFACE);
    uiHitAdd(x, y, w, h, HIT_PICK, -1);
    fontDraw(FONT_BOLD, 22, x + 28, y + 24, T(TITLES[app->pick]), COLOR_TEXT);
    int first = app->pick_cursor >= rows ? app->pick_cursor - rows + 1 : 0;
    for (int r = 0; r < rows && first + r < app->pick_count; r++) {
        int i = first + r, ry = y + 76 + r * 50;
        bool on = i == app->pick_cursor;
        if (on)
            uiRowHighlight(x + 12, ry, w - 24, 46);
        fontDrawClipped(on ? FONT_BOLD : FONT_REGULAR, 20, x + 28, ry + 10, w - 56, app->pick_names[i], COLOR_TEXT);
        uiHitAdd(x + 12, ry, w - 24, 46, HIT_PICK, i);
    }
    uiDrawFooter(T("[A] Choose  [B] Back"));
}
