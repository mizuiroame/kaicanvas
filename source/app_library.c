// SPDX-License-Identifier: AGPL-3.0-or-later
// The library: the notebooks as covers, "New" first; Recents; the trash.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "buttons.h"
#include "gfx.h"
#include "keyboard_system.h"
#include "lang.h"
#include "ui.h"
#include "util.h"

static App *g_sorting;  // For qsort's comparison.

void appLibraryFree(App *app)
{
    for (int i = 0; i < app->book_count; i++) {
        gfxImageChanged(app->books[i].cover);
        free(app->books[i].cover);
        free(app->books[i].entry.thumb.pixels);
    }
    free(app->books);
    app->books = NULL;
    app->book_count = app->shown_count = 0;
}

void appLibraryScan(App *app)
{
    app->listing = true;
    saverScan(app->tab == TAB_TRASH);
}

void appLibraryList(App *app, SaverResult *r)
{
    if (r->trash != (app->tab == TAB_TRASH))
        return;  // Of the tab it was in before.
    appLibraryFree(app);
    app->listing = false;
    app->books = calloc((size_t)r->list.count + 1, sizeof(*app->books));
    for (int i = 0; app->books && i < r->list.count; i++) {
        app->books[app->book_count++].entry = r->list.entries[i];
        r->list.entries[i].thumb.pixels = NULL;  // The app's now.
    }
    appLibraryArrange(app);
}

static int compareBooks(const void *pa, const void *pb)
{
    const LibraryEntry *a = &g_sorting->books[*(const int *)pa].entry, *b = &g_sorting->books[*(const int *)pb].entry;
    bool by_name = g_sorting->prefs.sort_by_name && g_sorting->tab != TAB_RECENTS;
    int names = utilCompareNames(a->title, b->title);
    if (by_name && names)
        return names;
    if (a->modified != b->modified)
        return a->modified > b->modified ? -1 : 1;
    return names ? names : strcmp(a->name, b->name);
}

void appLibraryArrange(App *app)
{
    app->shown_count = 0;
    for (int i = 0; i < app->book_count && i < LIBRARY_MAX; i++)
        app->order[app->shown_count++] = i;
    g_sorting = app;
    qsort(app->order, (size_t)app->shown_count, sizeof(app->order[0]), compareBooks);
    if (app->tab == TAB_RECENTS && app->shown_count > RECENTS_MAX)
        app->shown_count = RECENTS_MAX;
    int cells = appLibraryCells(app);
    app->cursor = app->cursor >= cells ? cells - 1 : app->cursor;
    app->cursor = app->cursor < 0 ? 0 : app->cursor;
    appLibraryScroll(app, 0);
}

int appLibraryCells(const App *app)
{
    return app->shown_count + (app->tab == TAB_NOTEBOOKS ? 1 : 0);
}

Notebook *appLibraryAt(App *app, int cell)
{
    int i = cell - (app->tab == TAB_NOTEBOOKS ? 1 : 0);
    return i >= 0 && i < app->shown_count ? &app->books[app->order[i]] : NULL;
}

int appLibraryRowsHeight(const App *app)
{
    return (appLibraryCells(app) + LIBRARY_COLUMNS - 1) / LIBRARY_COLUMNS * UI_CELL_H;
}

void appLibraryScroll(App *app, int dy)
{
    int max = appLibraryRowsHeight(app) - UI_LIST_H;
    max = max < 0 ? 0 : max;
    app->scroll += dy;
    app->scroll = app->scroll > max ? max : app->scroll < 0 ? 0 : app->scroll;
}

static void keepCursorShown(App *app)
{
    int top = app->cursor / LIBRARY_COLUMNS * UI_CELL_H;
    if (app->scroll > top)
        app->scroll = top;
    if (app->scroll < top + UI_CELL_H - UI_LIST_H)
        app->scroll = top + UI_CELL_H - UI_LIST_H;
    appLibraryScroll(app, 0);
}

static void moveCursor(App *app, int by)
{
    int cells = appLibraryCells(app), to = app->cursor + by;
    if (cells == 0)
        return;
    if (by == LIBRARY_COLUMNS && to >= cells && app->cursor / LIBRARY_COLUMNS < (cells - 1) / LIBRARY_COLUMNS)
        to = cells - 1;  // A shorter last row.
    if (to >= 0 && to < cells)
        app->cursor = to;
    keepCursorShown(app);
}

void appLibraryTab(App *app, int tab)
{
    if ((int)app->tab == tab)
        return;
    bool other_folder = (app->tab == TAB_TRASH) != (tab == TAB_TRASH);
    app->tab = (HomeTab)tab;
    app->cursor = app->scroll = 0;
    kineticStop(&app->kinetic);
    if (other_folder) {
        appLibraryFree(app);
        appLibraryScan(app);
    }
    appLibraryArrange(app);
}

void appLibraryActivate(App *app, int cell)
{
    app->cursor = cell;
    const Notebook *b = appLibraryAt(app, cell);
    if (!b && app->tab == TAB_NOTEBOOKS && cell == 0) {
        appOpenPanel(app, PANEL_NEW);
    } else if (b && app->tab == TAB_TRASH) {
        appOpenPanel(app, PANEL_OPTIONS);
    } else if (b) {
        saverOpen(b->entry.name, appNow());
        canvasOpen(app, b->entry.name);
    }
}

static void openOptions(App *app)
{
    if (appLibraryAt(app, app->cursor))
        appOpenPanel(app, PANEL_OPTIONS);
}

static void changeSort(App *app)
{
    app->prefs.sort_by_name = !app->prefs.sort_by_name;
    appSaveSettings(app);
    appLibraryArrange(app);
}

void appLibraryButtons(App *app, uint64_t pressed)
{
    if (pressed & (HidNpadButton_ZL | HidNpadButton_ZR))
        appLibraryTab(app, ((int)app->tab + (pressed & HidNpadButton_ZR ? 1 : TAB_COUNT - 1)) % TAB_COUNT);
    else if (pressed & HidNpadButton_A)
        appLibraryActivate(app, app->cursor);
    else if (pressed & HidNpadButton_X)
        openOptions(app);
    else if ((pressed & HidNpadButton_Y) && app->tab != TAB_TRASH)
        appOpenPanel(app, PANEL_NEW);
    else if ((pressed & HidNpadButton_Minus) && app->tab != TAB_RECENTS)
        changeSort(app);
    else if (pressed & BUTTONS_UP)
        moveCursor(app, -LIBRARY_COLUMNS);
    else if (pressed & BUTTONS_DOWN)
        moveCursor(app, LIBRARY_COLUMNS);
    else if (pressed & BUTTONS_LEFT)
        moveCursor(app, -1);
    else if (pressed & BUTTONS_RIGHT)
        moveCursor(app, 1);
    else if ((pressed & HidNpadButton_B) && app->tab != TAB_NOTEBOOKS)
        appLibraryTab(app, TAB_NOTEBOOKS);
}

void appLibraryTap(App *app, const HitRegion *r)
{
    switch (r->kind) {
    case HIT_TAB:
        appLibraryTab(app, r->arg);
        break;
    case HIT_BOOK:
        appLibraryActivate(app, r->arg);
        break;
    case HIT_BOOK_OPTIONS:
        app->cursor = r->arg;
        openOptions(app);
        break;
    case HIT_SORT:
        changeSort(app);
        break;
    default:
        break;
    }
}

void appLibraryRename(App *app, const Notebook *b)
{
    char title[STORE_TITLE_MAX];
    if (systemKeyboardInput(T("The notebook's title"), b->entry.title, title, sizeof(title), STORE_TITLE_MAX / 4) ==
            SYSTEM_KEYBOARD_OK && title[0])
        saverRename(b->entry.name, title, appNow());
    (void)app;
}

void appLibraryDuplicate(App *app, const Notebook *b)
{
    char title[STORE_TITLE_MAX + 32];
    snprintf(title, sizeof(title), T("%s (copy)"), b->entry.title);
    saverDuplicate(b->entry.name, title, appNow());
    (void)app;
}
