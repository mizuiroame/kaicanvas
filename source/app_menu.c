// SPDX-License-Identifier: AGPL-3.0-or-later
// The + menu in pages (groups with a Back), as KaiCards', its exit question, and the confirmations.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "buttons.h"
#include "lang.h"
#include "ui.h"

bool appMenuIsGroup(MenuItem item)
{
    return item == MENU_GROUP_NOTEBOOK || item == MENU_GROUP_PAGE || item == MENU_GROUP_EXPORT ||
           item == MENU_GROUP_VIEW;
}

static int add(MenuItem *out, int n, MenuItem item)
{
    out[n] = item;
    return n + 1;
}

static int notebookRows(App *app, MenuItem *out)
{
    int n = 0;
    if (app->view == VIEW_LIBRARY && app->tab == TAB_TRASH) {
        n = add(out, n, MENU_RESTORE);
        return add(out, n, MENU_DELETE);
    }
    n = add(out, n, MENU_RENAME);
    n = add(out, n, MENU_DUPLICATE);
    return add(out, n, MENU_TRASH);
}

static int pageRows(const App *app, MenuItem *out)
{
    int n = add(out, 0, MENU_ADD_PAGE);
    n = add(out, n, MENU_PAGE_PAPER);
    n = add(out, n, MENU_CLEAR_PAGE);
    return app->canvas.info.page_count > 1 ? add(out, n, MENU_DELETE_PAGE) : n;
}

// The page, then the notebook; pictures, then PDFs.
static int exportRows(MenuItem *out)
{
    int n = add(out, 0, MENU_EXPORT_PAGE);
    n = add(out, n, MENU_PDF_PAGE);
    n = add(out, n, MENU_EXPORT_NOTEBOOK);
    return add(out, n, MENU_PDF_NOTEBOOK);
}

static int viewRows(MenuItem *out)
{
    int n = add(out, 0, MENU_GUIDES);
    n = add(out, n, MENU_SYMMETRY);
    return add(out, n, MENU_FIT);
}

static int topRows(App *app, MenuItem *out)
{
    int n = 0;
    if (app->view == VIEW_CANVAS) {
        if (canvasReady(app)) {
            n = add(out, n, MENU_GROUP_EXPORT);
            n = add(out, n, MENU_LAYERS);
            n = add(out, n, MENU_GROUP_PAGE);
            n = add(out, n, MENU_GROUP_VIEW);
            n = add(out, n, MENU_RENAME);
        }
        n = add(out, n, MENU_LIBRARY);
    } else {
        if (app->tab != TAB_TRASH)
            n = add(out, n, MENU_NEW);
        if (appLibraryAt(app, app->cursor))
            n = add(out, n, MENU_GROUP_NOTEBOOK);
    }
    n = add(out, n, MENU_SETTINGS);
    return add(out, n, MENU_EXIT);
}

int appMenuRows(const App *app, MenuItem *out)
{
    App *a = (App *)app;  // Only looked at.
    switch (app->menu_page) {
    case MENU_GROUP_NOTEBOOK:
        return notebookRows(a, out);
    case MENU_GROUP_PAGE:
        return pageRows(a, out);
    case MENU_GROUP_EXPORT:
        return exportRows(out);
    case MENU_GROUP_VIEW:
        return viewRows(out);
    default:
        return topRows(a, out);
    }
}

bool appMenuOpensPage(MenuItem item)
{
    return appMenuIsGroup(item) || item == MENU_LAYERS || item == MENU_PAGE_PAPER || item == MENU_SYMMETRY;
}

void appOpenMenu(App *app)
{
    app->menu_page = MENU_TOP;
    app->menu_cursor = 0;
    app->menu_direct = false;
    appOpenPanel(app, PANEL_MENU);
}

void appOpenExport(App *app)
{
    if (!canvasReady(app))
        return;
    appOpenMenu(app);
    app->menu_page = MENU_GROUP_EXPORT;
    app->menu_direct = true;
}

void appMenuBack(App *app)
{
    MenuItem group = app->menu_page, rows[MENU_COUNT];
    if (group == MENU_TOP || app->menu_direct) {
        app->panel = PANEL_NONE;
        return;
    }
    app->menu_page = MENU_TOP;
    app->menu_cursor = 0;
    int n = appMenuRows(app, rows);
    for (int i = 0; i < n; i++)
        if (rows[i] == group)
            app->menu_cursor = i;
}

void appMenuReturn(App *app)
{
    app->menu_page = app->from_menu;
    app->menu_cursor = app->from_menu_cursor;
    app->panel = PANEL_MENU;
}

static void askTrash(App *app, const Notebook *b)
{
    char text[320];
    snprintf(text, sizeof(text), T("Move \"%s\" to the trash?"), b->entry.title[0] ? b->entry.title : b->entry.name);
    appAsk(app, CONFIRM_TRASH, b->entry.name, text);
}

static void askDelete(App *app, const Notebook *b)
{
    char text[320];
    snprintf(text, sizeof(text), T("Delete \"%s\" for good?"), b->entry.title[0] ? b->entry.title : b->entry.name);
    appAsk(app, CONFIRM_DELETE, b->entry.name, text);
}

static void libraryChosen(App *app, MenuItem item)
{
    const Notebook *b = appLibraryAt(app, app->cursor);
    if (!b)
        return;
    if (item == MENU_RENAME)
        appLibraryRename(app, b);
    else if (item == MENU_DUPLICATE)
        appLibraryDuplicate(app, b);
    else if (item == MENU_TRASH)
        askTrash(app, b);
    else if (item == MENU_RESTORE)
        saverUntrash(b->entry.name);
    else if (item == MENU_DELETE)
        askDelete(app, b);
}

static void canvasChosen(App *app, MenuItem item)
{
    if (item == MENU_FIT)
        canvasZoom(app, 0, 0, 0);
    else if (item == MENU_ADD_PAGE)
        canvasAddPage(app);
    else if (item == MENU_SYMMETRY)
        appEditSymmetry(app);
    else if (item == MENU_LAYERS)
        appEditLayers(app);
    else if (item == MENU_GUIDES)
        canvasToggleGuides(app);
    else if (item == MENU_PAGE_PAPER)
        appEditPaper(app);
    else if (item == MENU_CLEAR_PAGE)
        appAsk(app, CONFIRM_CLEAR_PAGE, "", T("Clear this page? It can be undone."));
    else if (item == MENU_DELETE_PAGE)
        appAsk(app, CONFIRM_DELETE_PAGE, "", T("Delete this page and all it has? It can't be undone."));
    else if (item == MENU_EXPORT_PAGE)
        canvasExport(app, false);
    else if (item == MENU_EXPORT_NOTEBOOK)
        canvasExport(app, true);
    else if (item == MENU_PDF_PAGE || item == MENU_PDF_NOTEBOOK)
        canvasExportPdf(app, item == MENU_PDF_NOTEBOOK);
    else if (item == MENU_RENAME)
        canvasRename(app);
    else if (item == MENU_LIBRARY)
        canvasLeave(app);
}

void appMenuChosen(App *app, MenuItem item)
{
    if (appMenuIsGroup(item)) {
        app->menu_page = item;
        app->menu_cursor = 0;
        return;
    }
    MenuItem page = app->menu_page;
    int cursor = app->menu_cursor;
    bool direct = app->menu_direct;
    app->panel = PANEL_NONE;
    if (item == MENU_SETTINGS) {
        app->settings_page = SET_MAIN;
        app->settings_cursor = 0;
        appOpenPanel(app, PANEL_SETTINGS);
    } else if (item == MENU_EXIT) {
        app->menu_cursor = 0;
        appOpenPanel(app, PANEL_EXIT);
    } else if (item == MENU_NEW) {
        appOpenPanel(app, PANEL_NEW);
    } else if (app->view == VIEW_CANVAS) {
        canvasChosen(app, item);
        if (app->panel == PANEL_TOOLS) {  // A page of the tools: Back comes back here.
            app->tools_from = FROM_MENU;
            app->from_menu = page;
            app->from_menu_cursor = cursor;
            app->menu_direct = direct;
        }
    } else {
        libraryChosen(app, item);
    }
}

static void moveIn(int *cursor, int count, uint64_t pressed)
{
    if ((pressed & BUTTONS_UP) && count)
        *cursor = (*cursor + count - 1) % count;
    else if ((pressed & BUTTONS_DOWN) && count)
        *cursor = (*cursor + 1) % count;
}

void appMenuButtons(App *app, uint64_t pressed)
{
    MenuItem rows[MENU_COUNT];
    int n = appMenuRows(app, rows);
    if (pressed & HidNpadButton_Plus) {  // + again asks to exit.
        app->menu_cursor = 0;
        app->panel = PANEL_EXIT;
    } else if (pressed & HidNpadButton_B) {
        appMenuBack(app);
    } else if ((pressed & HidNpadButton_A) && app->menu_cursor < n) {
        appMenuChosen(app, rows[app->menu_cursor]);
    } else {
        moveIn(&app->menu_cursor, n, pressed);
    }
}

void appExitButtons(App *app, uint64_t pressed)
{
    if (pressed & HidNpadButton_Plus)
        app->quit = true;
    else if (pressed & HidNpadButton_B)
        app->panel = PANEL_NONE;
    else if ((pressed & HidNpadButton_A) && app->menu_cursor == 0)
        app->quit = true;
    else if (pressed & HidNpadButton_A)
        app->panel = PANEL_NONE;
    else
        moveIn(&app->menu_cursor, 2, pressed);
}

// --- Confirmations ---

void appAsk(App *app, ConfirmKind kind, const char *name, const char *text)
{
    app->confirm = kind;
    app->confirm_cursor = 1;  // Cancel: a stray A does nothing.
    snprintf(app->confirm_name, sizeof(app->confirm_name), "%s", name);
    snprintf(app->confirm_text, sizeof(app->confirm_text), "%s", text);
    appOpenPanel(app, PANEL_CONFIRM);
}

void appConfirmChosen(App *app, bool yes)
{
    app->panel = PANEL_NONE;
    if (!yes)
        return;
    switch (app->confirm) {
    case CONFIRM_TRASH:
        saverTrash(app->confirm_name);
        break;
    case CONFIRM_DELETE:
        saverDelete(app->confirm_name);
        break;
    case CONFIRM_CLEAR_PAGE:
        canvasClearPage(app);
        break;
    case CONFIRM_DELETE_PAGE:
        canvasDeletePage(app);
        break;
    case CONFIRM_RESTORE:
        saverRestore(app->confirm_name);
        break;
    }
}

void appConfirmButtons(App *app, uint64_t pressed)
{
    if (pressed & HidNpadButton_B)
        appConfirmChosen(app, false);
    else if (pressed & HidNpadButton_A)
        appConfirmChosen(app, app->confirm_cursor == 0);
    else
        moveIn(&app->confirm_cursor, 2, pressed);
}
