// SPDX-License-Identifier: AGPL-3.0-or-later
// A new notebook's panel (title, a format suggested or any width and height in
// pixels, keeping the proportion, the paper and its cells), and this page's
// paper, a page of the tools panel. Numbers step with left and right, and A types them.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "keyboard_system.h"
#include "lang.h"
#include "pagesize.h"

enum { N_TITLE = 2000, N_FORMAT, N_WIDTH, N_HEIGHT, N_KEEP, N_PAPER, N_CELL, N_GRID, N_CREATE, N_SIZE };

#define TIMES "\xC3\x97"  // The multiplication sign.

static PanelRow newRow(int id, RowKind kind, const char *label, const char *value, bool is_name, const char *help)
{
    PanelRow r = {.id = id, .kind = kind, .label = label, .value_is_name = is_name, .help = help};
    snprintf(r.value, sizeof(r.value), "%.*s", (int)sizeof(r.value) - 1, value ? value : "");
    return r;
}

static PanelRow pxRow(int id, const char *label, int px, const char *help)
{
    char value[32];
    snprintf(value, sizeof(value), "%d px", px);
    return newRow(id, ROW_NUMBER, label, value, false, help);
}

bool appTypeNumber(App *app, const char *title, int now, int lo, int hi, int *out)
{
    char initial[16], typed[32];
    snprintf(initial, sizeof(initial), "%d", now);
    if (systemKeyboardInput(title, initial, typed, sizeof(typed), 6) != SYSTEM_KEYBOARD_OK)
        return false;
    char *end;
    long v = strtol(typed, &end, 10);
    while (*end == ' ')
        end++;
    if (end == typed || *end || v < lo || v > hi) {
        char text[NOTICE_TEXT_MAX];
        snprintf(text, sizeof(text), T("Type a whole number from %d to %d."), lo, hi);
        appNotice(app, NOTICE_ERROR, text);
        return false;
    }
    *out = (int)v;
    return true;
}

// The paper's rows, shared by both panels: the paper, its cells' size, and how many cells fit.
static int paperRows(const Page *page, PanelRow *rows, int ids[3], const char *const help[3])
{
    char value[96];
    int n = 0, px = pixelCellPixels(page->paper);
    paperTitle(page->paper, value, sizeof(value));
    rows[n++] = newRow(ids[0], ROW_STEP, N_("Paper"), value, false, help[0]);
    if (px)
        rows[n++] = pxRow(ids[1], N_("Cell size"), px, help[1]);
    if (pixelSide(page)) {
        snprintf(value, sizeof(value), "%d " TIMES " %d", pixelColumns(page), pixelRows(page));
        rows[n++] = newRow(ids[2], ROW_INFO, N_("Cells"), value, false, help[2]);
    }
    return n;
}

// --- A new notebook ---

static PageSizeEdit sizeEdit(const App *app)
{
    return (PageSizeEdit){app->prefs.new_w, app->prefs.new_h, app->prefs.new_keep, app->new_ratio_w,
                          app->new_ratio_h};
}

static void keepSize(App *app, PageSizeEdit e)
{
    app->prefs.new_w = e.w, app->prefs.new_h = e.h, app->prefs.new_keep = e.keep;
    app->new_ratio_w = e.ratio_w, app->new_ratio_h = e.ratio_h;
}

static Page newPage(const App *app)
{
    return (Page){.w = app->prefs.new_w, .h = app->prefs.new_h, .paper = app->prefs.new_paper};
}

int appNewRows(App *app, PanelRow *rows)
{
    static int ids[3] = {N_PAPER, N_CELL, N_GRID};
    static const char *const HELP[3] = {
        N_("Each page can have another. On pixel paper the pen fills whole cells."),
        N_("Any size from 4 to 256 pixels: A types it, left and right change it by one."),
        N_("Across and down: one pixel each in the picture of the cells.")};
    const Prefs *p = &app->prefs;
    int n = 0, format = pageFormatOf(p->new_w, p->new_h, p->new_paper);
    rows[n++] = newRow(N_TITLE, ROW_PICK, N_("Title"), app->new_title, false,
                       N_("Any letters: the file's own name is a plain one."));
    rows[n++] = newRow(N_FORMAT, ROW_STEP, N_("Format"), format < 0 ? N_("Custom") : pageFormatAt(format)->name, true,
                       N_("Sizes to start from. Width and height can be any others."));
    rows[n++] = pxRow(N_WIDTH, N_("Page width"), pagePx(p->new_w),
                      N_("From 144 to 2048 pixels of the page's picture: A types it, left and right change it."));
    rows[n++] = pxRow(N_HEIGHT, N_("Page height"), pagePx(p->new_h),
                      N_("From 144 to 2048 pixels of the page's picture: A types it, left and right change it."));
    rows[n++] = newRow(N_KEEP, ROW_STEP, N_("Keep proportion"), p->new_keep ? N_("On") : N_("Off"), true,
                       N_("Changing the width changes the height too, and the other way round."));
    Page page = newPage(app);
    n += paperRows(&page, rows + n, ids, HELP);
    rows[n++] = newRow(N_CREATE, ROW_ACTION, N_("Create"), NULL, false, NULL);
    return n;
}

void appNewOpen(App *app)
{
    snprintf(app->new_title, sizeof(app->new_title), T("Notebook %d"), app->book_count + 1);
    PageSizeEdit e = sizeEdit(app);
    pageSizeTakeRatio(&e);
    keepSize(app, e);
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appNewRows(app, rows);
    app->rows_cursor = n - 1;  // Create.
}

void appNewNotebook(App *app)
{
    saverCreateSized(app->new_title, app->prefs.new_w, app->prefs.new_h, app->prefs.new_paper, appNow());
    canvasOpen(app, "");
}

static void typeTitle(App *app)
{
    char title[STORE_TITLE_MAX];
    if (systemKeyboardInput(T("The notebook's title"), app->new_title, title, sizeof(title), STORE_TITLE_MAX / 4) ==
            SYSTEM_KEYBOARD_OK && title[0])
        snprintf(app->new_title, sizeof(app->new_title), "%s", title);
}

static void stepFormat(App *app, int step)
{
    Prefs *p = &app->prefs;
    int was = pageFormatOf(p->new_w, p->new_h, p->new_paper);
    const PageFormat *f = pageFormatAt(pageFormatStep(was, step));
    if (f->cell)
        p->new_paper = paperCells(f->cell);
    else if (was >= 0 && pageFormatAt(was)->cell)
        p->new_paper = PAPER_PLAIN;  // From pixel art to a page: its cells go too.
    PageSizeEdit e = sizeEdit(app);
    e.w = f->w, e.h = f->h;
    pageSizeTakeRatio(&e);
    keepSize(app, e);
}

// A side: typed (step 0) or stepped, by a cell on a paper of cells.
static void changeSide(App *app, bool width, int step)
{
    PageSizeEdit e = sizeEdit(app);
    int px = pixelCellPixels(app->prefs.new_paper), typed;
    if (step) {
        pageSizeStepSide(&e, width, step, px ? px : PAGE_PX_STEP);
    } else if (appTypeNumber(app, width ? T("Width in pixels") : T("Height in pixels"), pagePx(width ? e.w : e.h),
                             PAGE_PX_MIN, PAGE_PX_MAX, &typed)) {
        pageSizeSetSide(&e, width, typed);
    }
    keepSize(app, e);
}

static int cellChanged(App *app, int px, int step)
{
    int typed = px;
    if (step)
        return px + step;
    appTypeNumber(app, T("Cell size in pixels"), px, PIXEL_CELL_MIN, PIXEL_CELL_MAX, &typed);
    return typed;
}

void appNewActivate(App *app, int id, int step)
{
    Prefs *p = &app->prefs;
    switch (id) {
    case N_TITLE:
        typeTitle(app);
        break;
    case N_FORMAT:
        stepFormat(app, step);
        break;
    case N_WIDTH:
    case N_HEIGHT:
        changeSide(app, id == N_WIDTH, step);
        break;
    case N_KEEP: {
        PageSizeEdit e = sizeEdit(app);
        e.keep = !e.keep;
        pageSizeTakeRatio(&e);
        keepSize(app, e);
        break;
    }
    case N_PAPER:
        p->new_paper = paperStep(p->new_paper, step);
        break;
    case N_CELL:
        p->new_paper = paperCells(cellChanged(app, pixelCellPixels(p->new_paper), step));
        break;
    case N_CREATE:
        appNewNotebook(app);
        break;
    default:
        break;
    }
}

// --- This page's paper ---

int appPaperRows(App *app, PanelRow *rows)
{
    static int ids[3] = {N_PAPER, N_CELL, N_GRID};
    static const char *const NO_HELP[3] = {NULL, NULL, NULL};
    const Page *page = &app->canvas.page;
    int n = paperRows(page, rows, ids, NO_HELP);
    char size[48];
    snprintf(size, sizeof(size), "%d " TIMES " %d px", pagePx(page->w), pagePx(page->h));
    rows[n++] = newRow(N_SIZE, ROW_INFO, N_("Page size"), size, false, NULL);
    return n;
}

void appPaperActivate(App *app, int id, int step)
{
    Paper paper = app->canvas.page.paper, now = paper;
    if (id == N_PAPER)
        now = paperStep(paper, step);
    else if (id == N_CELL)
        now = paperCells(cellChanged(app, pixelCellPixels(paper), step));
    if (now != paper)
        canvasSetPaper(app, now);
}
