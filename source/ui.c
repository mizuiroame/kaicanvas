// SPDX-License-Identifier: AGPL-3.0-or-later
// A frame: the view, and the panel over it. The + menu and the questions, as KaiCards'.
#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "background.h"
#include "font.h"
#include "gfx.h"
#include "lang.h"
#include "ui_common.h"
#include "ui_notice.h"

#define PANEL_RADIUS 22
#define MENU_W 520
#define MENU_ROW_H 54

static const char *menuLabel(const App *app, MenuItem item)
{
    if (item == MENU_GUIDES)
        return app->prefs.guides_hidden ? T("Show the guides") : T("Hide the guides");
    if (item == MENU_RENAME && app->view == VIEW_CANVAS)
        return T("Rename the notebook");
    static const char *const LABELS[MENU_COUNT] = {
        [MENU_TOP] = "",
        [MENU_GROUP_NOTEBOOK] = N_("Notebook"),
        [MENU_GROUP_PAGE] = N_("Page"),
        [MENU_GROUP_EXPORT] = N_("Export"),
        [MENU_GROUP_VIEW] = N_("View"),
        [MENU_FIT] = N_("Fit the page to the screen"),
        [MENU_NEW] = N_("New notebook"),
        [MENU_RENAME] = N_("Rename"),
        [MENU_DUPLICATE] = N_("Duplicate"),
        [MENU_TRASH] = N_("Move to the trash"),
        [MENU_RESTORE] = N_("Put back"),
        [MENU_DELETE] = N_("Delete for good"),
        [MENU_ADD_PAGE] = N_("Add a page after this one"),
        [MENU_CLEAR_PAGE] = N_("Clear this page"),
        [MENU_DELETE_PAGE] = N_("Delete this page"),
        [MENU_EXPORT_PAGE] = N_("This page as a picture (PNG)"),
        [MENU_EXPORT_NOTEBOOK] = N_("Every page as a picture (PNG)"),
        [MENU_PDF_PAGE] = N_("This page as a PDF"),
        [MENU_PDF_NOTEBOOK] = N_("The whole notebook as a PDF"),
        [MENU_PAGE_PAPER] = N_("This page's paper"),
        [MENU_SYMMETRY] = N_("Symmetry"),
        [MENU_LAYERS] = N_("Layers"),
        [MENU_LIBRARY] = N_("Back to the library"),
        [MENU_SETTINGS] = N_("Settings"),
        [MENU_EXIT] = N_("Exit KaiCanvas"),
    };
    return LABELS[item][0] ? T(LABELS[item]) : "";
}

static void panelBox(int w, int h, int *x, int *y)
{
    *x = (GFX_WIDTH - w) / 2;
    *y = (GFX_HEIGHT - h) / 2;
    gfxFillRoundRect(*x, *y, w, h, PANEL_RADIUS, COLOR_SURFACE);
}

// The menu's name and version, or its page's name under a Back pill.
static void drawMenuHead(const App *app, int x, int y, int w)
{
    if (app->menu_page == MENU_TOP) {
        int name_w = fontDraw(FONT_BOLD, 22, x + 28, y + 24, "KaiCanvas", COLOR_ACCENT);
        fontDraw(FONT_REGULAR, 15, x + 28 + name_w + 12, y + 31, KAICANVAS_VERSION, COLOR_FAINT);
        return;
    }
    int tx = x + 28 + uiDrawPanelBack(x, y);
    gfxSetClip(tx, y, x + w - 28 - tx, 80);
    fontDrawMiddle(FONT_BOLD, 22, tx, y + 40.0f, menuLabel(app, app->menu_page), COLOR_TEXT);
    gfxResetClip();
}

static void drawMenu(App *app)
{
    uiDim();
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(app, rows), x, y;
    int top = app->menu_page == MENU_TOP ? 70 : 78;
    int w = MENU_W, h = top + n * MENU_ROW_H + 20;
    panelBox(w, h, &x, &y);
    uiHitAdd(x, y, w, h, HIT_MENU_ITEM, -1);
    drawMenuHead(app, x, y, w);
    for (int i = 0; i < n; i++) {
        int ry = y + top + i * MENU_ROW_H;
        bool on = i == app->menu_cursor;
        if (on)
            uiRowHighlight(x + 12, ry, w - 24, MENU_ROW_H - 6);
        MenuItem first_own = app->view == VIEW_CANVAS ? MENU_LIBRARY : MENU_SETTINGS;
        if (rows[i] == first_own && i > 0)  // A thin line before the app's own rows.
            gfxFillRect(x + 28, ry - 4, w - 56, 1, COLOR_SURFACE_HI);
        fontDrawMiddle(on ? FONT_BOLD : FONT_REGULAR, 21, x + 28, ry + (MENU_ROW_H - 6) / 2.0f, menuLabel(app, rows[i]),
                       COLOR_TEXT);
        if (appMenuOpensPage(rows[i]))
            gfxFillTriangleRight(x + w - 38, ry + MENU_ROW_H / 2 - 11, 10, 16, on ? COLOR_TEXT : COLOR_DIM);
        uiHitAdd(x + 12, ry, w - 24, MENU_ROW_H - 6, HIT_MENU_ITEM, i);
    }
    uiDrawFooter(app->menu_page == MENU_TOP ? T("[A] Choose  [B] Close  [+] Exit") : T("[A] Choose  [B] Back"));
}

static void drawTwoChoices(int cursor, const char *title, const char *first, const char *second, HitKind kind)
{
    uiDim();
    int w = MENU_W + 120, x, y;
    char lines[3][160];
    int nl = uiWrapLines(FONT_BOLD, 22, title, w - 56, lines, 3);
    int h = 40 + nl * 32 + 2 * MENU_ROW_H + 30;
    panelBox(w, h, &x, &y);
    uiHitAdd(x, y, w, h, HIT_MENU_ITEM, -1);
    for (int i = 0; i < nl; i++)
        fontDraw(FONT_BOLD, 22, x + 28, y + 22 + i * 32, lines[i], COLOR_TEXT);
    const char *answers[2] = {first, second};
    for (int i = 0; i < 2; i++) {
        int ry = y + 40 + nl * 32 + i * MENU_ROW_H;
        bool on = i == cursor;
        if (on)
            uiRowHighlight(x + 12, ry, w - 24, MENU_ROW_H - 4);
        fontDrawMiddle(on ? FONT_BOLD : FONT_REGULAR, 21, x + 28, ry + (MENU_ROW_H - 4) / 2.0f, answers[i], COLOR_TEXT);
        uiHitAdd(x + 12, ry, w - 24, MENU_ROW_H - 4, kind, i);
    }
}

static void drawExit(App *app)
{
    bool unsaved = saverState() == SAVER_ERROR;
    drawTwoChoices(app->menu_cursor,
                   unsaved ? T("The last strokes aren't saved, and would be lost. Exit KaiCanvas?") : T("Exit KaiCanvas?"),
                   T("Exit"), T("Cancel"), HIT_EXIT_ITEM);
    uiDrawFooter(T("[A] Choose  [B] Cancel  [+] Exit"));
}

static void drawConfirm(App *app)
{
    static const char *const ACTIONS[] = {
        [CONFIRM_TRASH] = N_("Move to the trash"),      [CONFIRM_DELETE] = N_("Delete for good"),
        [CONFIRM_CLEAR_PAGE] = N_("Clear this page"),   [CONFIRM_DELETE_PAGE] = N_("Delete this page"),
        [CONFIRM_RESTORE] = N_("Restore the backup"),
    };
    drawTwoChoices(app->confirm_cursor, app->confirm_text, T(ACTIONS[app->confirm]), T("Cancel"), HIT_CONFIRM_ITEM);
    uiDrawFooter(T("[A] Choose  [B] Cancel"));
}

static void drawPanel(App *app)
{
    switch (app->panel) {
    case PANEL_MENU:
        drawMenu(app);
        break;
    case PANEL_EXIT:
        drawExit(app);
        break;
    case PANEL_CONFIRM:
        drawConfirm(app);
        break;
    case PANEL_SETTINGS:
    case PANEL_OPTIONS:
    case PANEL_NEW:
    case PANEL_TOOLS:
        uiDrawRowsPanel(app);
        break;
    case PANEL_PICK:
        uiDrawPick(app);
        break;
    case PANEL_NONE:
        break;
    }
}

void uiDraw(App *app, uint64_t now_ns)
{
    uiHitReset();
    const uint32_t *background = backgroundPixels();
    if (background && app->view == VIEW_LIBRARY)
        gfxCopyFrame(background);
    else
        gfxClear(COLOR_BG);
    if (app->view == VIEW_LIBRARY)
        uiDrawLibrary(app);
    else
        uiDrawCanvas(app, now_ns);
    drawPanel(app);
    NoticeView views[NOTICE_STACK + 1];
    int count = noticeVisible(&app->notices, now_ns, views);
    uiDrawNotices(views, count);
    uiDrawPointer(app);
}
