// SPDX-License-Identifier: AGPL-3.0-or-later
// Starting and ending, what the saver says, and whose the buttons and the touches are.
#include "app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "applog.h"
#include "background.h"
#include "buttons.h"
#include "lang.h"
#include "measure.h"
#include "mousecore.h"
#include "theme.h"
#include "ui.h"

int64_t appNow(void)
{
    return (int64_t)time(NULL);
}

void appNotice(App *app, NoticeKind kind, const char *text)
{
    noticePush(&app->notices, kind, text, app->now_ns);
}

void appNoticeError(App *app, StoreError error)
{
    static const char *const TEXTS[] = {
        [STORE_OK] = N_("It couldn't be done."),
        [STORE_MISSING] = N_("The notebook isn't there any more, or it can't be opened."),
        [STORE_FOREIGN] = N_("That file isn't a KaiCanvas notebook."),
        [STORE_NEWER] = N_("That notebook was made by a newer KaiCanvas."),
        [STORE_DAMAGED] = N_("That notebook is damaged. Its file is kept as it is."),
        [STORE_FULL] = N_("The SD card is full."),
        [STORE_IO] = N_("The SD card couldn't be read or written."),
        [STORE_MEMORY] = N_("There isn't enough memory."),
        [STORE_TOO_BIG] = N_("That page has more than KaiCanvas can show."),
    };
    appNotice(app, NOTICE_ERROR, T(TEXTS[error >= STORE_OK && error <= STORE_TOO_BIG ? (int)error : 0]));
}

static void settingsPath(const App *app, char *out, size_t size)
{
    snprintf(out, size, "%s/settings.txt", app->folder);
}

void appSaveSettings(App *app)
{
    char path[APP_FOLDER_MAX + 32];
    settingsPath(app, path, sizeof(path));
    if (!prefsSave(&app->prefs, path))
        appNotice(app, NOTICE_ERROR, T("The settings couldn't be saved."));
}

bool appInit(App *app, const char *folder)
{
    memset(app, 0, sizeof(*app));
    snprintf(app->folder, sizeof(app->folder), "%s", folder);
    snprintf(app->notebooks, sizeof(app->notebooks), "%s/notebooks", folder);
    mkdir(app->notebooks, 0777);
    appLogSetFolder(folder);
    appLog("KaiCanvas %s starting", KAICANVAS_VERSION);
    prefsDefaults(&app->prefs);
    char path[APP_FOLDER_MAX + 32];
    settingsPath(app, path, sizeof(path));
    if (!prefsLoad(&app->prefs, path))
        appLog("settings: can't be read");
    for (int i = 0; i < TOOL_COLORS; i++) {
        toolSetCustom(false, i, app->prefs.pen_custom[i]);
        toolSetCustom(true, i, app->prefs.marker_custom[i]);
    }
    saverSetExportGuides(app->prefs.export_guides);
    themeApply(app->prefs.accent);
    snprintf(path, sizeof(path), "%s/lang", folder);
    languagesFind(path);
    if (!languageUse(app->prefs.language))
        snprintf(app->prefs.language, sizeof(app->prefs.language), "en");
    if (app->prefs.background[0])
        backgroundLoad(app->folder, app->prefs.background, app->prefs.background_blur);
    measureStart(folder);  // Off, unless it is a test copy.
    canvasInit(&app->canvas);
    if (!saverStart(app->notebooks))
        return false;
    appLibraryScan(app);
    return true;
}

bool appFree(App *app)
{
    drawEnd(app);
    appMouseStop(app);
    bool saved = saverStop();
    measureWrite();
    char path[APP_FOLDER_MAX + 32];
    settingsPath(app, path, sizeof(path));
    prefsSave(&app->prefs, path);
    canvasFree(&app->canvas);
    appLibraryFree(app);
    return saved;
}

void appOpenPanel(App *app, Panel panel)
{
    if (app->view == VIEW_CANVAS)
        drawEnd(app);
    if (panel == PANEL_TOOLS && !canvasReady(app))
        return;
    if (panel == PANEL_OPTIONS || panel == PANEL_TOOLS) {
        app->rows_cursor = 0;
        app->tools_symmetry = app->tools_layers = app->tools_paper = false;
        app->tools_from = FROM_NONE;
    }
    app->panel = panel;
    if (panel == PANEL_NEW)
        appNewOpen(app);
    kineticStop(&app->kinetic);
}

// --- The saver ---

static void exported(App *app, const SaverResult *r)
{
    char text[NOTICE_TEXT_MAX];
    if (r->pdf) {
        if (r->error == STORE_OK)
            snprintf(text, sizeof(text), T("Saved as a PDF in exports: %s"), r->file);
        appNotice(app, r->error == STORE_OK ? NOTICE_DONE : NOTICE_ERROR,
                  r->error == STORE_OK ? text : T("The PDF couldn't be written to the SD card."));
        return;
    }
    if (r->error != STORE_OK && r->count == 0) {
        appNotice(app, NOTICE_ERROR,
                  r->error == STORE_IO ? T("The picture couldn't be written to the SD card.") : T("It couldn't be done."));
        return;
    }
    if (r->error != STORE_OK)
        snprintf(text, sizeof(text), T("Only %d pictures could be saved in exports, the first one: %s"), r->count,
                 r->file);
    else if (r->count == 1)
        snprintf(text, sizeof(text), T("Saved as a picture in exports: %s"), r->file);
    else
        snprintf(text, sizeof(text), T("%d pictures saved in exports, the first one: %s"), r->count, r->file);
    appNotice(app, r->error == STORE_OK ? NOTICE_DONE : NOTICE_ERROR, text);
}

static void saverSays(App *app, SaverResult *r)
{
    switch (r->kind) {
    case SAVER_OPENED:
        canvasOpened(app, r);
        break;
    case SAVER_PAGE:
        canvasPage(app, r);
        break;
    case SAVER_LIST:
        appLibraryList(app, r);
        break;
    case SAVER_CHANGED:
        if (r->error != STORE_OK)
            appNoticeError(app, r->error);
        if (app->view == VIEW_LIBRARY)
            appLibraryScan(app);
        break;
    case SAVER_RESTORED:
        if (r->error == STORE_OK)
            appNotice(app, NOTICE_DONE, T("The backup is in its place. The damaged file is kept beside it."));
        else
            appNotice(app, NOTICE_ERROR, T("No backup could be restored. Nothing was changed."));
        if (app->view == VIEW_LIBRARY)
            appLibraryScan(app);
        break;
    case SAVER_FAILING:
        appNotice(app, NOTICE_ERROR,
                  r->error == STORE_FULL ? T("The SD card is full: strokes aren't being saved. Make room and they will be.")
                                         : T("Strokes aren't being saved. It's tried again every few seconds."));
        break;
    case SAVER_SAVED:
        appNotice(app, NOTICE_DONE, T("Everything is saved now."));
        break;
    case SAVER_EXPORTED:
        exported(app, r);
        break;
    case SAVER_CLOSED:
        break;
    }
}

void appUpdate(App *app, uint64_t now_ns)
{
    app->now_ns = now_ns;
    SaverResult r;
    while (saverPoll(&r)) {
        saverSays(app, &r);
        saverResultFree(&r);
    }
    int step = kineticStep(&app->kinetic, now_ns);
    if (step && app->view == VIEW_LIBRARY)
        appLibraryScroll(app, step);
    if (app->view == VIEW_CANVAS)
        canvasUpdate(app);
    appMouseUpdate(app);
    appUpdatesTick(app);
}

// --- Buttons ---

// The right stick as the d-pad, off the canvas (there it moves the page).
static uint64_t rightStickAsDpad(uint64_t pressed)
{
    static const uint64_t MAP[4][2] = {{HidNpadButton_StickRUp, HidNpadButton_Up},
                                       {HidNpadButton_StickRDown, HidNpadButton_Down},
                                       {HidNpadButton_StickRLeft, HidNpadButton_Left},
                                       {HidNpadButton_StickRRight, HidNpadButton_Right}};
    for (int i = 0; i < 4; i++)
        if (pressed & MAP[i][0])
            pressed = (pressed & ~MAP[i][0]) | MAP[i][1];
    return pressed;
}

void appHandlePad(App *app, const PadInput *input, uint64_t now_ns)
{
    const PadInput without_mouse = mousePad(*input, app->mouse.on ? mouseSides() : 0), *pad = &without_mouse;
    app->now_ns = now_ns;
    uint64_t pressed = pad->pressed;
    app->zl_held = (pad->held & HidNpadButton_ZL) != 0;
    if (pressed & ~BUTTONS_STICKS)
        kineticStop(&app->kinetic);
    if (app->panel != PANEL_NONE || app->view != VIEW_CANVAS)
        pressed = rightStickAsDpad(pressed);
    switch (app->panel) {
    case PANEL_MENU:
        appMenuButtons(app, pressed);
        return;
    case PANEL_EXIT:
        appExitButtons(app, pressed);
        return;
    case PANEL_CONFIRM:
        appConfirmButtons(app, pressed);
        return;
    case PANEL_SETTINGS:
    case PANEL_OPTIONS:
    case PANEL_NEW:
    case PANEL_TOOLS:
        appPanelButtons(app, pressed);
        return;
    case PANEL_PICK:
        appPickButtons(app, pressed);
        return;
    case PANEL_NONE:
        break;
    }
    if ((pressed & HidNpadButton_Plus) && app->view == VIEW_CANVAS && (pad->held & HidNpadButton_ZL))
        appOpenExport(app);
    else if (pressed & HidNpadButton_Plus)
        appOpenMenu(app);
    else if (app->view == VIEW_CANVAS)
        canvasPad(app, pad);
    else
        appLibraryButtons(app, pressed);
}

// --- Touch ---

static void tappedRow(App *app, const HitRegion *r)
{
    if (r->arg < 0)
        return;
    int row = r->kind == HIT_ROW ? r->arg : r->arg / 2, dir = r->kind == HIT_ROW ? 0 : r->arg % 2 ? 1 : -1;
    *appPanelCursor(app) = row;
    appPanelActivate(app, row, dir);
}

static void tappedOut(App *app)
{
    if (app->panel == PANEL_PICK)
        app->panel = PANEL_SETTINGS;
    else if (app->panel == PANEL_CONFIRM)
        appConfirmChosen(app, false);
    else
        app->panel = PANEL_NONE;
}

void appTapped(App *app, const HitRegion *r)
{
    MenuItem rows[MENU_COUNT];
    switch (r->kind) {
    case HIT_NOTICE:
        noticeDismiss(&app->notices, (uint64_t)r->arg, app->now_ns);
        break;
    case HIT_OVERLAY_OUT:
        tappedOut(app);
        break;
    case HIT_MENU_BUTTON:
        appOpenMenu(app);
        break;
    case HIT_MENU_ITEM:
        if (r->arg >= 0 && r->arg < appMenuRows(app, rows))
            appMenuChosen(app, rows[r->arg]);
        break;
    case HIT_EXIT_ITEM:
        app->quit = r->arg == 0;
        app->panel = PANEL_NONE;
        break;
    case HIT_CONFIRM_ITEM:
        appConfirmChosen(app, r->arg == 0);
        break;
    case HIT_ROW:
    case HIT_ROW_STEP:
        tappedRow(app, r);
        break;
    case HIT_PANEL_BACK:
        if (app->panel == PANEL_MENU)
            appMenuBack(app);
        else
            appPanelBack(app);
        break;
    case HIT_PICK:
        if (r->arg >= 0)
            appPickChoose(app, r->arg);
        break;
    default:
        if (app->view == VIEW_CANVAS)
            canvasTap(app, r);
        else
            appLibraryTap(app, r);
        break;
    }
}

// A finger on the controls: taps, and drags of the library's list.
static void uiSample(App *app, const GestureSample *s)
{
    bool touching = s->count > 0;
    int x = touching ? (int)s->touches[0].x : 0, y = touching ? (int)s->touches[0].y : 0;
    TouchEvent e = touchUpdate(&app->touch, touching, x, y, s->time_ns);
    const HitRegion *r = e.type == TOUCH_NONE ? NULL : uiHitFind(e.start_x, e.start_y);
    if (e.type == TOUCH_PRESS) {
        kineticStop(&app->kinetic);
    } else if (e.type == TOUCH_TAP && r) {
        HitRegion copy = *r;
        appTapped(app, &copy);
    } else if (e.type == TOUCH_DRAG && app->view == VIEW_LIBRARY && app->panel == PANEL_NONE && r &&
               (r->kind == HIT_LIST || r->kind == HIT_BOOK || r->kind == HIT_BOOK_OPTIONS)) {
        appLibraryScroll(app, -e.dy);
        kineticDrag(&app->kinetic, -e.dy, s->time_ns);
    } else if (e.type == TOUCH_DRAG_END) {
        kineticRelease(&app->kinetic, s->time_ns);
    }
}

void appHandleTouch(App *app, const GestureSample *samples, int count, uint64_t now_ns)
{
    app->now_ns = now_ns;
    for (int i = 0; i < count; i++) {
        const GestureSample *s = &samples[i];
        bool touching = s->count > 0;
        // Whose the fingers are is decided when the first comes down, until all are lifted.
        if (touching && !app->touching_canvas && !app->touching_ui) {
            const HitRegion *r = uiHitFind((int)s->touches[0].x, (int)s->touches[0].y);
            app->touching_canvas = app->view == VIEW_CANVAS && app->panel == PANEL_NONE && r && r->kind == HIT_CANVAS;
            app->touching_ui = !app->touching_canvas;
        }
        if (app->touching_canvas)
            canvasGesture(app, s);
        else
            uiSample(app, s);
        if (!touching)
            app->touching_canvas = app->touching_ui = false;
    }
}
