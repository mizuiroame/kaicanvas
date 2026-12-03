// SPDX-License-Identifier: AGPL-3.0-or-later
// The panels in rows: Settings (Library, Drawing, Display, About), a
// notebook's options, a new notebook, the canvas' tools; and the lists to choose from.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "brush.h"
#include "hsv.h"
#include "pixel.h"
#include "shape.h"
#include "symmetry.h"
#include "buttons.h"
#include "inkview.h"
#include "keyboard_system.h"
#include "lang.h"
#include "theme.h"
#include "ui.h"

enum {
    R_OPEN_LIBRARY, R_OPEN_DRAWING, R_OPEN_DISPLAY, R_OPEN_ABOUT,
    R_FOLDER, R_PICTURES, R_PAPER, R_SIZE, R_BACKUPS,
    R_SMOOTHING, R_SPEED_WIDTH, R_HAND, R_FINGER, R_CURSOR, R_MOUSE, R_MOUSE_SPEED,
    R_LANGUAGE, R_ACCENT, R_BACKGROUND, R_BLUR, R_CLOCK, R_TOOLBAR, R_HELP,
    R_RENAME, R_DUPLICATE, R_TRASH, R_RESTORE, R_DELETE, R_INFO,
    R_TITLE, R_CREATE,
    R_EXPORT_GUIDES, R_TOOL, R_COLOR, R_WIDTH, R_PAGE_PAPER, R_ZOOM_FIT, R_TEXT_EDIT, R_TEXT_DELETE, R_SHAPE, R_SYMMETRY, R_SYM_MODE, R_SYM_X, R_SYM_Y, R_SYM_MIDDLE, R_ERASES, R_LAYERS, R_BRUSH, R_LASSO_ALL, R_LASSO_DELETE,
    R_CREDITS, R_UPDATE_AUTO, R_UPDATE_NOW, R_HUE, R_SATURATION, R_BRIGHTNESS, R_ORIGINAL,
};

static const char *const COLOR_NAMES[2][TOOL_COLORS] = {
    {N_("Black"), N_("Blue"), N_("Red"), N_("Green"), N_("Orange"), N_("Purple"), N_("Brown"), N_("Gray")},
    {N_("Yellow"), N_("Green"), N_("Light blue"), N_("Pink"), N_("Orange"), N_("Purple"), N_("Red"), N_("Gray")},
};

const char *pageSizeName(PageSize size)
{
    static const char *const NAMES[SIZE_COUNT] = {N_("Screen (16:9)"), N_("A4"), N_("Letter")};
    return NAMES[size >= 0 && size < SIZE_COUNT ? (int)size : 0];
}

static PanelRow row(int id, RowKind kind, const char *label, const char *help)
{
    return (PanelRow){.id = id, .kind = kind, .label = label, .help = help};
}

static PanelRow named(int id, RowKind kind, const char *label, const char *value, const char *help)
{
    PanelRow r = row(id, kind, label, help);
    snprintf(r.value, sizeof(r.value), "%.*s", (int)sizeof(r.value) - 1, value);  // Cut where it must be.
    r.value_is_name = true;
    return r;
}

static PanelRow plain(int id, RowKind kind, const char *label, const char *value, const char *help)
{
    PanelRow r = named(id, kind, label, value, help);
    r.value_is_name = false;
    return r;
}

static PanelRow number(int id, const char *label, const char *format, double value, const char *help)
{
    PanelRow r = row(id, ROW_STEP, label, help);
    snprintf(r.value, sizeof(r.value), format, value);
    return r;
}

static const char *yesNo(bool on)
{
    return on ? N_("On") : N_("Off");
}

// --- What each panel has ---

static int mainRows(PanelRow *rows)
{
    rows[0] = row(R_OPEN_LIBRARY, ROW_OPEN, N_("Library"), N_("Where notebooks are, and how new ones begin."));
    rows[1] = row(R_OPEN_DRAWING, ROW_OPEN, N_("Drawing"), N_("How strokes are made, and the hand and the sticks."));
    rows[2] = row(R_OPEN_DISPLAY, ROW_OPEN, N_("Display"), N_("Language, colors, clock and background."));
    rows[3] = plain(R_OPEN_ABOUT, ROW_OPEN, N_("About"), "KaiCanvas " KAICANVAS_VERSION,
                    N_("KaiCanvas' version, updates, credits and licenses."));
    return 4;
}

static int aboutRows(const App *app, PanelRow *rows)
{
    rows[0] = row(R_CREDITS, ROW_OPEN, N_("Credits and licenses"), N_("Who made KaiCanvas, and its licenses."));
    rows[1] = named(R_UPDATE_AUTO, ROW_STEP, N_("Look for new versions"), yesNo(app->prefs.update_check),
                    N_("Asks GitHub once a day whether there's a newer KaiCanvas, and says so."));
    rows[2] = plain(R_UPDATE_NOW, ROW_ACTION, N_("New version"), "",
                    N_("A looks for one now, or installs the one found (checked against GitHub's SHA-256)."));
    appUpdatesValue(app, rows[2].value, sizeof(rows[2].value));
    return 3;
}

static int libraryRows(const App *app, PanelRow *rows)
{
    char pictures[sizeof(rows[0].value)];  // Too long to show: none.
    if (!exportFolder(app->notebooks, pictures, sizeof(pictures)))
        pictures[0] = 0;
    rows[0] = named(R_SIZE, ROW_STEP, N_("New page size"), pageSizeName(app->prefs.new_size),
                    N_("The pages of new notebooks."));
    rows[1] = named(R_PAPER, ROW_STEP, N_("New paper"), paperName(app->prefs.new_paper),
                    N_("The paper of new notebooks. Each page can have another."));
    rows[2] = plain(R_FOLDER, ROW_INFO, N_("Folder"), app->notebooks, N_("Copy this folder to your PC now and then."));
    rows[3] = plain(R_PICTURES, ROW_INFO, N_("Pictures"), pictures,
                    N_("Pages saved as pictures (PNG) with the + menu, on the canvas."));
    rows[4] = named(R_BACKUPS, ROW_INFO, N_("Backups"), N_("3, a day apart"),
                    N_("Made when a notebook is opened, beside it. If it's ever damaged, one can be restored."));
    rows[5] = named(R_EXPORT_GUIDES, ROW_STEP, N_("Guides in pictures and PDFs"), yesNo(app->prefs.export_guides),
                    N_("The paper's lines, grid or dots in what's saved with the + menu."));
    return 6;
}

static int drawingRows(const App *app, PanelRow *rows)
{
    static const char *const HANDS[PREFS_HAND_STEPS] = {N_("Off"), "25%", "35%", "50%"};
    const Prefs *p = &app->prefs;
    rows[0] = number(R_SMOOTHING, N_("Smoothing"), "%.0f%%", p->smoothing * 25, N_("Strokes follow the hand's tremble less."));
    rows[1] = named(R_SPEED_WIDTH, ROW_STEP, N_("Thinner when fast"), yesNo(p->speed_width),
                    N_("The pen's width comes from its speed: the screen doesn't feel how hard it's pressed."));
    rows[2] = named(R_HAND, ROW_STEP, N_("Hand zone"), HANDS[p->hand_zone],
                    N_("The bottom of the screen doesn't draw, for resting the hand."));
    rows[3] = named(R_FINGER, ROW_STEP, N_("One finger"), p->finger_pans ? N_("Moves the page") : N_("Draws"),
                    N_("Moving the page is for drawing with the sticks."));
    rows[4] = number(R_CURSOR, N_("Cursor speed"), "%.0f", p->cursor_speed + 1, N_("The left stick's cursor."));
    rows[5] = named(R_MOUSE, ROW_STEP, N_("Joy-Con mouse"), yesNo(p->mouse),
                    N_("New, hardly tried: a Joy-Con 2 sliding on the table draws with its L or R button."));
    if (!p->mouse)
        return 6;
    rows[6] = number(R_MOUSE_SPEED, N_("Mouse speed"), "%.0f", p->mouse_speed + 1, N_("How far the pointer goes."));
    return 7;
}

static int displayRows(const App *app, PanelRow *rows)
{
    const Prefs *p = &app->prefs;
    int n = 0;
    rows[n++] = plain(R_LANGUAGE, ROW_STEP, N_("Language"), languageName(languageIndex(p->language)),
                      N_("KaiCanvas' language."));
    rows[n++] = named(R_ACCENT, ROW_STEP, N_("Accent color"), themeAccentName(p->accent),
                      N_("The color of the chosen row and the buttons."));
    rows[n++] = named(R_CLOCK, ROW_STEP, N_("Clock"), p->clock_24h ? N_("24-hour") : N_("12-hour"),
                      N_("The time at the top right."));
    rows[n] = plain(R_BACKGROUND, ROW_PICK, N_("Background"), p->background[0] ? p->background : N_("None"),
                    N_("A picture of yours behind the library: put JPEG or PNG files in KaiCanvas' Backgrounds folder."));
    rows[n++].value_is_name = !p->background[0];
    if (p->background[0])
        rows[n++] = plain(R_BLUR, ROW_STEP, N_("Background blur"), backgroundBlurName(p->background_blur),
                          N_("How soft the picture behind is."));
    rows[n++] = named(R_TOOLBAR, ROW_STEP, N_("Toolbar"), p->toolbar_right ? N_("Right") : N_("Left"),
                      N_("The side of the canvas it's on."));
    rows[n++] = named(R_HELP, ROW_STEP, N_("Help on the canvas"), yesNo(p->canvas_help),
                      N_("The line of buttons under it: without it the page has more room."));
    return n;
}

static int optionRows(App *app, PanelRow *rows)
{
    const Notebook *b = appLibraryAt(app, app->cursor);
    int n = 0;
    if (!b)
        return 0;
    bool good = b->entry.error == STORE_OK;
    if (app->tab == TAB_TRASH) {
        rows[n++] = row(R_RESTORE, ROW_ACTION, N_("Put back"), N_("Back among the notebooks."));
        rows[n++] = row(R_DELETE, ROW_ACTION, N_("Delete for good"), N_("It can't be recovered."));
        return n;
    }
    if (good) {
        rows[n++] = row(R_RENAME, ROW_ACTION, N_("Rename"), N_("Its title. The file's name doesn't change."));
        rows[n++] = row(R_DUPLICATE, ROW_ACTION, N_("Duplicate"), N_("A copy of it, with its pages."));
    }
    rows[n++] = row(R_TRASH, ROW_ACTION, N_("Move to the trash"), N_("It can be put back from the Trash tab."));
    char pages[32];
    snprintf(pages, sizeof(pages), "%d", b->entry.page_count);
    if (good)
        rows[n++] = plain(R_INFO, ROW_INFO, N_("Pages"), pages, NULL);
    rows[n++] = plain(R_INFO, ROW_INFO, N_("File"), b->entry.name, NULL);
    return n;
}

static int newRows(const App *app, PanelRow *rows)
{
    rows[0] = plain(R_TITLE, ROW_PICK, N_("Title"), app->new_title, N_("Any letters: the file's own name is a plain one."));
    rows[1] = named(R_SIZE, ROW_STEP, N_("Page size"), pageSizeName(app->prefs.new_size), NULL);
    rows[2] = named(R_PAPER, ROW_STEP, N_("Paper"), paperName(app->prefs.new_paper), NULL);
    rows[3] = row(R_CREATE, ROW_ACTION, N_("Create"), NULL);
    return 4;
}

static int wrap(int v, int step, int count);

// The chosen color as hue, saturation and brightness, and its original back if it was changed.
static int colorRows(App *app, PanelRow *rows)
{
    Tool tool = (Tool)app->prefs.tool;
    Hsv c = hsvFromRgb(toolColor(tool, *canvasColor(app)));
    int n = 0;
    rows[n++] = number(R_HUE, N_("Hue"), "%g°", c.hue * 360.0 / HSV_HUE_STEPS, NULL);
    rows[n++] = number(R_SATURATION, N_("Saturation"), "%g %%", c.saturation * 100.0 / HSV_LEVEL_STEPS, NULL);
    rows[n++] = number(R_BRIGHTNESS, N_("Brightness"), "%g %%", c.value * 100.0 / HSV_LEVEL_STEPS, NULL);
    if (toolIsCustom(tool, *canvasColor(app)))
        rows[n++] = row(R_ORIGINAL, ROW_ACTION, N_("Original color"), NULL);
    return n;
}

static int stepped(int v, int step, int most)
{
    v += step;
    return v < 0 ? 0 : v > most ? most : v;
}

static void stepColor(App *app, int id, int step)
{
    Hsv c = hsvFromRgb(toolColor((Tool)app->prefs.tool, *canvasColor(app)));
    if (id == R_HUE)
        c.hue = wrap(c.hue, step, HSV_HUE_STEPS);
    else if (id == R_SATURATION)
        c.saturation = stepped(c.saturation, step, HSV_LEVEL_STEPS);
    else
        c.value = stepped(c.value, step, HSV_LEVEL_STEPS);
    canvasSetCustom(app, (int)(TOOL_CUSTOM | hsvToRgb(c)));
}

// The tools panel, its cursor on the row with this id.
static void openToolsOn(App *app, int id)
{
    appOpenPanel(app, PANEL_TOOLS);
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(app, rows);
    for (int i = 0; i < n; i++)
        if (rows[i].id == id)
            *appPanelCursor(app) = i;
}

void appEditColor(App *app)
{
    openToolsOn(app, R_HUE);
}

void appEditSymmetry(App *app)
{
    appOpenPanel(app, PANEL_TOOLS);
    app->tools_symmetry = true;
    app->rows_cursor = 0;
}

void appEditPaper(App *app)
{
    openToolsOn(app, R_PAGE_PAPER);
}

// The axis' place, as a share of the page.
static PanelRow axisRow(int id, const char *label, int32_t at, int32_t size)
{
    return number(id, label, "%.0f%%", 100.0 * at / (size > 0 ? size : 1), NULL);
}

static int symmetryRows(App *app, PanelRow *rows)
{
    Symmetry mode = (Symmetry)app->prefs.symmetry;
    const Canvas *c = &app->canvas;
    int n = 0;
    rows[n++] = named(R_SYM_MODE, ROW_STEP, N_("Symmetry"), symmetryName(mode), NULL);
    if (mode == SYMMETRY_VERTICAL || mode == SYMMETRY_BOTH)
        rows[n++] = axisRow(R_SYM_X, N_("Vertical axis"), c->axis_x, c->page.w);
    if (mode == SYMMETRY_HORIZONTAL || mode == SYMMETRY_BOTH)
        rows[n++] = axisRow(R_SYM_Y, N_("Horizontal axis"), c->axis_y, c->page.h);
    if (mode != SYMMETRY_OFF)
        rows[n++] = row(R_SYM_MIDDLE, ROW_ACTION, N_("Axes to the middle"), NULL);
    return n;
}

static int toolRows(App *app, PanelRow *rows)
{
    Tool tool = (Tool)app->prefs.tool;
    int n = 0;
    if (app->tools_symmetry)
        return symmetryRows(app, rows);
    if (app->tools_layers)
        return appLayerRows(app, rows);
    rows[n++] = named(R_TOOL, ROW_STEP, N_("Tool"), toolName(tool), NULL);
    if (tool == TOOL_PEN && !pixelSide(&app->canvas.page))  // On pixel paper the pen fills cells.
        rows[n++] = named(R_BRUSH, ROW_STEP, N_("Brush"), brushName((Brush)app->prefs.brush), NULL);
    if (tool == TOOL_SHAPE)
        rows[n++] = named(R_SHAPE, ROW_STEP, N_("Shape"), shapeName((ShapeKind)app->prefs.shape), NULL);
    if (tool == TOOL_PEN || tool == TOOL_MARKER || tool == TOOL_TEXT || tool == TOOL_SHAPE)
    {
        bool custom = toolIsCustom(tool, *canvasColor(app));
        rows[n++] = named(R_COLOR, ROW_STEP, N_("Color"),
                          custom ? N_("Custom") : COLOR_NAMES[tool == TOOL_MARKER][*canvasColor(app)], NULL);
        n += colorRows(app, rows + n);
    }
    if (tool != TOOL_HAND && tool != TOOL_LASSO)
        rows[n++] = number(R_WIDTH, tool == TOOL_TEXT ? N_("Size") : N_("Width"), "%g pt",
                           toolWidth(tool, *canvasWidth(app)) / 64.0, NULL);
    if (tool == TOOL_ERASER)
        rows[n++] = named(R_ERASES, ROW_STEP, N_("Erases"),
                          app->prefs.eraser_cuts ? N_("Only where it goes") : N_("Whole strokes"), NULL);
    if (tool == TOOL_LASSO) {
        rows[n++] = row(R_LASSO_ALL, ROW_ACTION, N_("Choose everything on this layer"), NULL);
        if (lassoChosen(app))
            rows[n++] = row(R_LASSO_DELETE, ROW_ACTION, N_("Delete what's chosen"), NULL);
    }
    if (tool == TOOL_TEXT && textChosen(app)) {
        rows[n++] = row(R_TEXT_EDIT, ROW_ACTION, N_("Edit the chosen text"), NULL);
        rows[n++] = row(R_TEXT_DELETE, ROW_ACTION, N_("Delete the chosen text"), NULL);
    }
    if (tool == TOOL_PEN || tool == TOOL_MARKER || tool == TOOL_SHAPE)
        rows[n++] = named(R_SYMMETRY, ROW_ACTION, N_("Symmetry"), symmetryName((Symmetry)app->prefs.symmetry), NULL);
    char layer[LAYER_NAME_MAX];
    layerTitle(&app->canvas.page.layers.at[pageActiveIndex(&app->canvas.page)], layer, sizeof(layer));
    rows[n++] = plain(R_LAYERS, ROW_ACTION, N_("Layers"), layer, NULL);
    rows[n++] = named(R_PAGE_PAPER, ROW_STEP, N_("This page's paper"), paperName(app->canvas.page.paper), NULL);
    rows[n++] = row(R_ZOOM_FIT, ROW_ACTION, N_("Fit the page to the screen"), NULL);
    return n;
}

int appPanelRows(App *app, PanelRow *rows)
{
    switch (app->panel) {
    case PANEL_OPTIONS:
        return optionRows(app, rows);
    case PANEL_NEW:
        return newRows(app, rows);
    case PANEL_TOOLS:
        return toolRows(app, rows);
    default:
        break;
    }
    switch (app->settings_page) {
    case SET_MAIN:
        return mainRows(rows);
    case SET_LIBRARY:
        return libraryRows(app, rows);
    case SET_DRAWING:
        return drawingRows(app, rows);
    case SET_DISPLAY:
        return displayRows(app, rows);
    case SET_ABOUT:
        return aboutRows(app, rows);
    default:
        return 0;  // Credits: drawn as text.
    }
}

const char *appPanelTitle(App *app)
{
    static const char *const PAGES[] = {N_("Settings"), N_("Library"), N_("Drawing"), N_("Display"), N_("About"),
                                         N_("Credits and licenses")};
    const Notebook *b;
    switch (app->panel) {
    case PANEL_OPTIONS:
        b = appLibraryAt(app, app->cursor);
        return b && b->entry.title[0] ? b->entry.title : b ? b->entry.name : "";
    case PANEL_NEW:
        return T("New notebook");
    case PANEL_TOOLS:
        return app->tools_symmetry ? T("Symmetry") : app->tools_layers ? T("Layers") : T("Tools and page");
    default:
        return T(PAGES[app->settings_page]);
    }
}

int *appPanelCursor(App *app)
{
    return app->panel == PANEL_SETTINGS ? &app->settings_cursor : &app->rows_cursor;
}

// --- What they do ---

static int wrap(int v, int step, int count)
{
    return (v + step + count) % count;
}

static int clampStep(int v, int step, int count)
{
    v += step;
    return v < 0 ? 0 : v >= count ? count - 1 : v;
}

static void openPick(App *app, PickKind kind)
{
    app->pick = kind;
    app->pick_cursor = app->pick_count = 0;
    if (kind == PICK_LANGUAGE) {
        for (int i = 0; i < languagesCount() && i < PICK_MAX; i++)
            snprintf(app->pick_names[app->pick_count++], BACKGROUND_NAME_MAX, "%s", languageName(i));
        app->pick_cursor = languageIndex(app->prefs.language);
    } else {
        snprintf(app->pick_names[0], BACKGROUND_NAME_MAX, "%s", T("None"));
        app->pick_count = 1 + (int)backgroundList(app->folder, app->pick_names + 1, PICK_MAX - 1 < BACKGROUND_MAX_IMAGES ? PICK_MAX - 1 : BACKGROUND_MAX_IMAGES);
        for (int i = 1; i < app->pick_count; i++)
            if (!strcmp(app->pick_names[i], app->prefs.background))
                app->pick_cursor = i;
    }
    app->panel = PANEL_PICK;
}

void appPickChoose(App *app, int index)
{
    if (index < 0 || index >= app->pick_count)
        return;
    Prefs *p = &app->prefs;
    if (app->pick == PICK_LANGUAGE) {
        snprintf(p->language, sizeof(p->language), "%s", languageId(index));
        if (!languageUse(p->language))
            appNotice(app, NOTICE_ERROR, T("That language's file can't be read."));
    } else {
        snprintf(p->background, sizeof(p->background), "%s", index ? app->pick_names[index] : "");
        if (!backgroundLoad(app->folder, p->background, p->background_blur) && index)
            appNotice(app, NOTICE_ERROR, T("That picture can't be read."));
    }
    appSaveSettings(app);
    app->panel = PANEL_SETTINGS;
}

void appPickButtons(App *app, uint64_t pressed)
{
    if (pressed & HidNpadButton_B)
        app->panel = PANEL_SETTINGS;
    else if (pressed & HidNpadButton_A)
        appPickChoose(app, app->pick_cursor);
    else if (pressed & (BUTTONS_UP | BUTTONS_DOWN))
        app->pick_cursor = wrap(app->pick_cursor, pressed & BUTTONS_UP ? -1 : 1, app->pick_count);
}

// Left and right go through the languages, as in the other Kai apps: each shows at once.
static void stepLanguage(App *app, int step)
{
    Prefs *p = &app->prefs;
    snprintf(p->language, sizeof(p->language), "%s", languageId(wrap(languageIndex(p->language), step, languagesCount())));
    if (!languageUse(p->language))
        appNotice(app, NOTICE_ERROR, T("That language's file can't be read."));
}

static void setDisplay(App *app, int id, int step)
{
    Prefs *p = &app->prefs;
    switch (id) {
    case R_LANGUAGE:
        stepLanguage(app, step);
        break;
    case R_BACKGROUND:
        openPick(app, PICK_BACKGROUND);
        break;
    case R_ACCENT:
        p->accent = wrap(p->accent, step, THEME_ACCENT_COUNT);
        themeApply(p->accent);
        break;
    case R_BLUR:
        p->background_blur = wrap(p->background_blur, step, BLUR_COUNT);
        backgroundSetBlur(p->background_blur);
        break;
    case R_CLOCK:
        p->clock_24h = !p->clock_24h;
        break;
    case R_TOOLBAR:
        p->toolbar_right = !p->toolbar_right;
        break;
    default:
        p->canvas_help = !p->canvas_help;
        break;
    }
}

static void setDrawing(App *app, int id, int step)
{
    Prefs *p = &app->prefs;
    switch (id) {
    case R_SMOOTHING:
        p->smoothing = clampStep(p->smoothing, step, PREFS_SMOOTHING_STEPS);
        break;
    case R_SPEED_WIDTH:
        p->speed_width = !p->speed_width;
        break;
    case R_HAND:
        p->hand_zone = wrap(p->hand_zone, step, PREFS_HAND_STEPS);
        break;
    case R_FINGER:
        p->finger_pans = !p->finger_pans;
        break;
    case R_MOUSE:
        appMouseSet(app, !p->mouse);
        break;
    case R_MOUSE_SPEED:
        p->mouse_speed = clampStep(p->mouse_speed, step, PREFS_SPEED_STEPS);
        break;
    default:
        p->cursor_speed = clampStep(p->cursor_speed, step, PREFS_SPEED_STEPS);
        break;
    }
}

static void doOption(App *app, int id)
{
    static const struct { int id; MenuItem item; } AS_MENU[] = {
        {R_RENAME, MENU_RENAME}, {R_DUPLICATE, MENU_DUPLICATE}, {R_TRASH, MENU_TRASH},
        {R_RESTORE, MENU_RESTORE}, {R_DELETE, MENU_DELETE},
    };
    for (size_t i = 0; i < sizeof(AS_MENU) / sizeof(AS_MENU[0]); i++)
        if (AS_MENU[i].id == id)
            appMenuChosen(app, AS_MENU[i].item);  // The same, with its question.
}

static void typeTitle(App *app)
{
    char title[STORE_TITLE_MAX];
    if (systemKeyboardInput(T("The notebook's title"), app->new_title, title, sizeof(title), STORE_TITLE_MAX / 4) ==
            SYSTEM_KEYBOARD_OK && title[0])
        snprintf(app->new_title, sizeof(app->new_title), "%s", title);
}

void appNewNotebook(App *app)
{
    saverCreate(app->new_title, app->prefs.new_size, app->prefs.new_paper, appNow());
    canvasOpen(app, "");
}

static void doTool(App *app, int id, int step)
{
    switch (id) {
    case R_TOOL:
        canvasSetTool(app, (Tool)wrap(app->prefs.tool, step, TOOL_COUNT));
        break;
    case R_COLOR:
        canvasStepColor(app, step);
        break;
    case R_HUE:
    case R_SATURATION:
    case R_BRIGHTNESS:
        stepColor(app, id, step);
        break;
    case R_ORIGINAL:
        canvasSetCustom(app, 0);
        appSaveSettings(app);  // Kept as the steps are.
        break;
    case R_WIDTH:
        canvasStepWidth(app, step);
        break;
    case R_PAGE_PAPER:
        canvasSetPaper(app, (Paper)wrap((int)app->canvas.page.paper, step, PAPER_COUNT));
        break;
    case R_ERASES:
        app->prefs.eraser_cuts = !app->prefs.eraser_cuts;
        break;
    case R_BRUSH:
        app->prefs.brush = wrap(app->prefs.brush, step, BRUSH_COUNT);
        break;
    case R_SYMMETRY:
        appEditSymmetry(app);
        break;
    case R_LAYERS:
        appEditLayers(app);
        break;
    case R_SYM_MODE:
        app->prefs.symmetry = wrap(app->prefs.symmetry, step, SYMMETRY_COUNT);
        break;
    case R_SYM_X:
    case R_SYM_Y:
        symmetryStep(app, id == R_SYM_X, step);
        break;
    case R_SYM_MIDDLE:
        symmetryReset(app);
        break;
    case R_SHAPE:
        app->prefs.shape = wrap(app->prefs.shape, step, SHAPE_COUNT);
        break;
    case R_TEXT_EDIT:
        app->panel = PANEL_NONE;
        textEditChosen(app);
        break;
    case R_TEXT_DELETE:
        app->panel = PANEL_NONE;
        textDelete(app);
        break;
    case R_LASSO_ALL:
        app->panel = PANEL_NONE;
        lassoChooseAll(app);
        break;
    case R_LASSO_DELETE:
        app->panel = PANEL_NONE;
        lassoDelete(app);
        break;
    default:
        app->panel = PANEL_NONE;
        canvasZoom(app, 0, 0, 0);
        break;
    }
}

static void doSetting(App *app, int id, int step)
{
    if (id <= R_OPEN_ABOUT) {
        app->settings_page = SET_LIBRARY + (id - R_OPEN_LIBRARY);
        app->settings_cursor = 0;
    } else if (id == R_CREDITS) {
        app->settings_page = SET_CREDITS;
        app->settings_cursor = 0;
    } else if (id == R_EXPORT_GUIDES) {
        app->prefs.export_guides = !app->prefs.export_guides;
        saverSetExportGuides(app->prefs.export_guides);
    } else if (id == R_UPDATE_AUTO) {
        app->prefs.update_check = !app->prefs.update_check;
    } else if (id == R_UPDATE_NOW) {
        appUpdatesActivate(app);
    } else if (id == R_SIZE) {
        app->prefs.new_size = (PageSize)wrap((int)app->prefs.new_size, step, SIZE_COUNT);
    } else if (id == R_PAPER) {
        app->prefs.new_paper = (Paper)wrap((int)app->prefs.new_paper, step, PAPER_COUNT);
    } else if (id >= R_SMOOTHING && id <= R_MOUSE_SPEED) {
        setDrawing(app, id, step);
    } else if (id >= R_LANGUAGE && id <= R_HELP) {
        setDisplay(app, id, step);
    }
}

// The cursor back on the row with this id, if rows came or went above it (the pen's Brush row on pixel paper).
static void keepCursorOn(App *app, int id)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(app, rows);
    for (int i = 0; i < n; i++)
        if (rows[i].id == id)
            *appPanelCursor(app) = i;
}

void appPanelActivate(App *app, int index, int dir)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(app, rows);
    if (index < 0 || index >= n || (dir && rows[index].kind != ROW_STEP))
        return;
    int id = rows[index].id, step = dir ? dir : 1;
    if (app->panel == PANEL_TOOLS && app->tools_layers)
        appLayerActivate(app, id, step);
    else if (app->panel == PANEL_TOOLS)
        doTool(app, id, step);
    else if (app->panel == PANEL_OPTIONS)
        doOption(app, id);
    else if (id == R_TITLE)
        typeTitle(app);
    else if (id == R_CREATE)
        appNewNotebook(app);
    else
        doSetting(app, id, step);
    if (rows[index].kind == ROW_STEP && index == *appPanelCursor(app))
        keepCursorOn(app, id);
    if (rows[index].kind == ROW_STEP)
        appSaveSettings(app);
}

void appPanelBack(App *app)
{
    if (app->panel == PANEL_SETTINGS && app->settings_page == SET_CREDITS) {
        app->settings_page = SET_ABOUT;
        app->settings_cursor = 0;  // Credits' row.
        return;
    }
    if (app->panel == PANEL_SETTINGS && app->settings_page != SET_MAIN) {
        app->settings_cursor = app->settings_page - SET_LIBRARY;
        app->settings_page = SET_MAIN;
        return;
    }
    app->panel = PANEL_NONE;
}

void appPanelButtons(App *app, uint64_t pressed)
{
    PanelRow rows[PANEL_ROWS_MAX];
    int n = appPanelRows(app, rows), *cursor = appPanelCursor(app);
    if (pressed & HidNpadButton_B)
        appPanelBack(app);
    else if (n == 0)
        return;
    else if ((pressed & HidNpadButton_Minus) && app->panel == PANEL_TOOLS)
        app->panel = PANEL_NONE;
    else if (pressed & HidNpadButton_A)
        appPanelActivate(app, *cursor, 0);
    else if (pressed & BUTTONS_LEFT)
        appPanelActivate(app, *cursor, -1);
    else if (pressed & BUTTONS_RIGHT)
        appPanelActivate(app, *cursor, 1);
    else if (pressed & (BUTTONS_UP | BUTTONS_DOWN))
        *cursor = wrap(*cursor, pressed & BUTTONS_UP ? -1 : 1, n);
    n = appPanelRows(app, rows);  // It may have fewer rows now.
    cursor = appPanelCursor(app);
    if (*cursor >= n)
        *cursor = n > 0 ? n - 1 : 0;
}
