// SPDX-License-Identifier: AGPL-3.0-or-later
// KaiCanvas' state and what the buttons, the sticks and the touch screen do
// with it. The screens (ui*.c) only draw it. Everything on the card goes
// through the saver (saver.h): nothing here waits for it.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_pad.h"
#include "gesture.h"
#include "inktools.h"
#include "kinetic.h"
#include "mouse.h"
#include "notice.h"
#include "prefs.h"
#include "saver.h"
#include "stickcursor.h"
#include "stroke.h"
#include "sysinfo.h"
#include "tiles.h"
#include "touch.h"
#include "ui_hit.h"
#include "viewport.h"

#define APP_FOLDER_MAX 448
#define PANEL_ROWS_MAX 12
#define PICK_MAX 80
#define LIBRARY_COLUMNS 5
#define RECENTS_MAX 10
#define TILE_BUDGET_NS 4000000ull  // A frame's, for making tiles.

typedef enum { VIEW_LIBRARY, VIEW_CANVAS } View;
typedef enum { TAB_NOTEBOOKS, TAB_RECENTS, TAB_TRASH, TAB_COUNT } HomeTab;
typedef enum {
    PANEL_NONE,
    PANEL_MENU,
    PANEL_EXIT,
    PANEL_CONFIRM,
    PANEL_SETTINGS,
    PANEL_OPTIONS,  // A notebook's.
    PANEL_NEW,      // A new notebook.
    PANEL_TOOLS,    // The canvas': tool, paper, pages.
    PANEL_PICK,
} Panel;

typedef enum {
    MENU_TOP,  // Not a row: the menu's own page.
    MENU_GROUP_NOTEBOOK,
    MENU_GROUP_PAGE,
    MENU_GROUP_EXPORT,  // The canvas': pictures and PDFs (also the strip's Export).
    MENU_GROUP_VIEW,    // The canvas': guides, symmetry, fit.
    MENU_NEW,
    MENU_RENAME,
    MENU_DUPLICATE,
    MENU_TRASH,
    MENU_RESTORE,
    MENU_DELETE,
    MENU_ADD_PAGE,
    MENU_CLEAR_PAGE,
    MENU_DELETE_PAGE,
    MENU_EXPORT_PAGE,
    MENU_EXPORT_NOTEBOOK,
    MENU_PDF_PAGE,
    MENU_PDF_NOTEBOOK,
    MENU_PAGE_PAPER,
    MENU_GUIDES,
    MENU_FIT,
    MENU_SYMMETRY,
    MENU_LAYERS,
    MENU_LIBRARY,
    MENU_SETTINGS,
    MENU_EXIT,
    MENU_COUNT,
} MenuItem;

// Where a page of the tools panel was opened from: Back goes there (none: it closes).
typedef enum { FROM_NONE, FROM_TOOLS, FROM_MENU } PanelFrom;

typedef enum { SET_MAIN, SET_LIBRARY, SET_DRAWING, SET_DISPLAY, SET_ABOUT, SET_CREDITS } SettingsPage;

// A row of a panel in pages: what it does and shows.
typedef enum {
    ROW_OPEN,    // Opens a page.
    ROW_STEP,    // A value: left and right change it.
    ROW_PICK,    // A value chosen with A (the keyboard, or a list).
    ROW_ACTION,  // Does something.
    ROW_INFO,    // Only shows a value.
    ROW_NUMBER,  // A number: left and right step it, A (or a tap off its arrows) types it.
} RowKind;

typedef struct {
    int id;
    RowKind kind;
    const char *label;   // English, shown with T().
    char value[200];
    bool value_is_name;  // value goes through T().
    const char *help;    // English, shown with T().
} PanelRow;

typedef enum { CONFIRM_TRASH, CONFIRM_DELETE, CONFIRM_CLEAR_PAGE, CONFIRM_DELETE_PAGE, CONFIRM_RESTORE } ConfirmKind;
typedef enum { PICK_LANGUAGE, PICK_BACKGROUND } PickKind;

// A notebook as the library shows it.
typedef struct {
    LibraryEntry entry;
    uint32_t *cover;  // thumb's pixels, 0xAABBGGRR, made when first shown.
} Notebook;

typedef enum { DRAW_BY_FINGER, DRAW_BY_PAD, DRAW_BY_MOUSE } DrawBy;
typedef enum { STROKE_NONE, STROKE_INK, STROKE_ERASING, STROKE_PANNING, STROKE_TEXT, STROKE_PIXELS, STROKE_LASSO } StrokeState;
typedef enum { LASSO_NONE, LASSO_DRAWING, LASSO_MOVING, LASSO_SCALING } LassoMode;

typedef struct {
    // The notebook open.
    char name[LIBRARY_NAME_MAX];
    NotebookInfo info;
    int page_index;
    Page page;
    bool opening, loading;  // Waiting for the notebook, or for its page.
    int opens_left_behind;  // Notebooks left before they opened: the saver will still say they did.
    Viewport view;
    TileCache tiles;
    bool zooming;           // Fingers or a stick are changing the zoom now.
    uint64_t zoom_ns;       // When it last changed.
    // Drawing.
    Gesture gesture;
    StrokeState stroke;
    DrawBy by;              // Whose the stroke is.
    StrokeBuilder builder;
    bool straight;          // A straight line from where it began.
    int64_t *erasing;       // What the eraser went over in this stroke,
    int erasing_count, erasing_capacity;
    float erase_x, erase_y; // and where it was, units.
    InkPoint *cut_path;     // Where the eraser that cuts went in this stroke, units.
    int cut_count, cut_capacity;
    int32_t axis_x, axis_y; // Symmetry's axes, units (app_symmetry.c).
    InkPoint *pixels;       // The pixel pen's cells in this stroke (app_pixel.c),
    int pixel_count;
    float pixel_x, pixel_y; // and where it was, units.
    StickCursor cursor;     // Layout pixels.
    bool cursor_shown;
    // The text tool (app_text.c).
    int64_t text_id;        // The text chosen (its frame shown; color and size go to it), 0 none.
    int64_t text_hit;       // The text under the finger when it came down, 0 none.
    float text_x, text_y;   // Where it came down, and how far it went since, units.
    float text_dx, text_dy;
    bool text_moved;
    // The lasso (app_lasso.c).
    InkPoint *lasso;        // The path being drawn around, units.
    int lasso_count, lasso_capacity;
    int64_t *chosen;        // What it chose (on the active layer).
    int chosen_count, chosen_capacity;
    LassoMode lasso_mode;
    float lasso_x, lasso_y, lasso_dx, lasso_dy, lasso_scale;  // Where a drag began, how far, how much bigger.
} Canvas;

// The Joy-Con mouse (app_mouse.c).
typedef struct {
    bool on;         // Started,
    bool tried;      // or tried to, in this session.
    bool shown;      // Its pointer.
    float x, y;      // Layout pixels.
    uint32_t buttons;
    uint64_t last_ns;
} AppMouse;

typedef struct {
    char folder[APP_FOLDER_MAX];     // KaiCanvas' own files (next to the NRO).
    char notebooks[APP_FOLDER_MAX + 16];
    Prefs prefs;
    SysInfo sys;
    Notices notices;
    TouchTracker touch;
    Kinetic kinetic;
    bool touching_canvas, touching_ui;  // Where the fingers now down began.
    bool quit;
    bool zl_held;  // The canvas' help line shows what ZL and another button do.
    uint64_t now_ns;

    View view;
    HomeTab tab;
    Panel panel;
    int menu_cursor;
    MenuItem menu_page;  // MENU_TOP, or the group open.

    // The library: the folder's notebooks, or the trash's.
    Notebook *books;
    int book_count;
    int order[LIBRARY_MAX];  // As shown.
    int shown_count;
    int cursor, scroll;      // In what's shown ("New" is the first in the Notebooks tab); pixels.
    bool listing;

    Canvas canvas;
    AppMouse mouse;

    // Panels.
    int settings_page, settings_cursor, rows_cursor;
    bool tools_symmetry;  // The tools panel shows its Symmetry page,
    bool tools_layers;    // or its Layers page,
    bool tools_paper;     // or This page's paper.
    PanelFrom tools_from;   // Where that page came from,
    MenuItem from_menu;     // and the + menu's page and row, if from there.
    int from_menu_cursor;
    bool menu_direct;       // The + menu opened on a group (the strip's Export): Back closes it.
    int new_ratio_w, new_ratio_h;  // The New notebook panel's proportion kept (units).
    char new_title[STORE_TITLE_MAX];
    PickKind pick;
    int pick_cursor, pick_count;
    char pick_names[PICK_MAX][BACKGROUND_NAME_MAX];
    ConfirmKind confirm;
    int confirm_cursor;
    char confirm_text[320];
    char confirm_name[LIBRARY_NAME_MAX];  // The notebook it's about.

    // Updates (app_update.c).
    unsigned update_seen;  // The update status last said.
    bool update_manual;    // Asked from Settings: "up to date" and failures are said.
} App;

bool appInit(App *app, const char *folder);
// False if something couldn't be saved.
bool appFree(App *app);
void appUpdate(App *app, uint64_t now_ns);
void appHandlePad(App *app, const PadInput *pad, uint64_t now_ns);
// Every sample of the panel since the last frame, oldest first.
void appHandleTouch(App *app, const GestureSample *samples, int count, uint64_t now_ns);
void appHandleMouse(App *app, const MouseSample *samples, int count, uint64_t now_ns);
bool appMouseStart(App *app);
void appMouseStop(App *app);
// The setting: on starts the mouse (and stays off if it can't), off ends it.
void appMouseSet(App *app, bool on);
void appMouseUpdate(App *app);

// A frame's times, microseconds: since the one before began, and its work up to showing it (measure.h).
void appMeasure(App *app, uint64_t between_us, uint64_t work_us);

// Shared between app*.c files.
void appNotice(App *app, NoticeKind kind, const char *text);
void appNoticeError(App *app, StoreError error);
int64_t appNow(void);  // Unix seconds.
void appOpenPanel(App *app, Panel panel);
void appAsk(App *app, ConfirmKind kind, const char *name, const char *text);
void appSaveSettings(App *app);
void appTapped(App *app, const HitRegion *r);

// Updates (app_update.c): the daily look on GitHub, and Settings > About's rows.
void appStartUpdates(App *app, const char *nro_path);
void appStopUpdates(void);
void appUpdatesTick(App *app);
void appUpdatesActivate(App *app);
void appUpdatesValue(const App *app, char *out, size_t size);

// The library (app_library.c).
void appLibraryScan(App *app);
void appLibraryList(App *app, SaverResult *r);
void appLibraryFree(App *app);
void appLibraryArrange(App *app);
int appLibraryCells(const App *app);  // "New" counted.
int appLibraryRowsHeight(const App *app);
// The notebook in a cell, NULL for "New" (or out of range).
Notebook *appLibraryAt(App *app, int cell);
void appLibraryButtons(App *app, uint64_t pressed);
void appLibraryTap(App *app, const HitRegion *r);
void appLibraryScroll(App *app, int dy);
void appLibraryActivate(App *app, int cell);
void appLibraryTab(App *app, int tab);
void appLibraryRename(App *app, const Notebook *b);
void appLibraryDuplicate(App *app, const Notebook *b);

// The canvas (app_canvas.c, app_draw.c).
void canvasInit(Canvas *c);
void canvasFree(Canvas *c);
void canvasOpen(App *app, const char *name);
void canvasOpened(App *app, SaverResult *r);
void canvasPage(App *app, SaverResult *r);
void canvasLeave(App *app);
void canvasGoTo(App *app, int page_index);
void canvasNext(App *app);  // A new page after the last.
void canvasAddPage(App *app);
void canvasDeletePage(App *app);
void canvasClearPage(App *app);
void canvasSetPaper(App *app, Paper paper);
void canvasRename(App *app);
// The page shown, or every page, saved as pictures in exports/ (the saver says when).
void canvasExport(App *app, bool every_page);
void canvasExportPdf(App *app, bool every_page);
void canvasUndo(App *app);
void canvasRedo(App *app);
void canvasPad(App *app, const PadInput *pad);
void canvasTap(App *app, const HitRegion *r);
void canvasGesture(App *app, const GestureSample *sample);
void canvasUpdate(App *app);
void canvasArea(const App *app, float area[4]);  // Layout: x0, y0, x1, y1.
bool canvasReady(const App *app);
void canvasZoom(App *app, float factor, float x, float y);
void canvasSetTool(App *app, Tool tool);
int *canvasColor(App *app);  // The tool's color and width in prefs, to show or change.
int *canvasWidth(App *app);
void canvasStepColor(App *app, int by);
void canvasStepWidth(App *app, int by);
// A stroke at layout pixels (app_draw.c).
void drawBegin(App *app, float x, float y, DrawBy by);
void drawMove(App *app, float x, float y);
void drawEnd(App *app);
void drawCancel(App *app);
// A new item on the page (its id, and a text's box, are set here; the page takes its points), as one operation.
// The shape being dragged (shape.h's points, SHAPE_POINTS_MAX long); how many.
int canvasShape(const App *app, InkPoint *out);
InkKind canvasInkKind(const App *app);  // What the pen or highlighter draws now (its brush's kind).
// The chosen color of the tool changed by hand (TOOL_CUSTOM | 0xRRGGBB, or 0: the original); kept in settings.
void canvasSetCustom(App *app, int value);
// The tools panel, on the hue of the chosen color (a tap on the chosen swatch).
void appEditColor(App *app);
// This page's paper: a page of the tools panel (the + menu's Page > "This page's paper").
void appEditPaper(App *app);
int appPaperRows(App *app, PanelRow *rows);
void appPaperActivate(App *app, int id, int step);
// The New notebook panel (app_new.c).
void appNewOpen(App *app);
int appNewRows(App *app, PanelRow *rows);
void appNewActivate(App *app, int id, int step);
// A number typed with the system keyboard, from lo to hi; false (with a notice if it wasn't one) otherwise.
bool appTypeNumber(App *app, const char *title, int now, int lo, int hi, int *out);
// The + menu on its Export group (the strip's Export, ZL and +).
void appOpenExport(App *app);
// Hides the paper's guides while drawing, or shows them again (kept in settings).
void canvasToggleGuides(App *app);
// Each piece left of what the eraser that cuts is going over (for drawing them until it's lifted).
void canvasCutPieces(App *app, void (*fn)(void *context, const InkItem *piece), void *context);
// Erases these items as the eraser does (one operation).
void canvasEraseItems(App *app, const int64_t *ids, int count);
// The pixel pen (app_pixel.c): on a pixel paper the pen fills whole cells. Points in units.
bool pixelBegin(App *app, float x, float y);
void pixelMove(App *app, float x, float y);
void pixelEnd(App *app);
void pixelCancel(App *app);
// A shape's line (points) as cells, kept as an item; false if the page isn't a pixel paper.
bool pixelShape(App *app, const InkPoint *points, int count);
// The cells of the pixel stroke being drawn, as an item (its points the canvas'); false if there's none.
bool canvasPixelStroke(const App *app, InkItem *out);
// Symmetry (app_symmetry.c): the axes to the page's middle (on cells' edges on a pixel paper).
void symmetryReset(App *app);
// Moves an axis (the vertical one, or the horizontal) a step: a cell, or 1/32 of the page.
void symmetryStep(App *app, bool vertical, int step);
// The points across the mode's mirror k into out; false if the mode has no mirror k.
bool canvasMirror(const App *app, int k, const InkPoint *in, int count, InkPoint *out);
// With symmetry on: item (owned) and its mirrors kept as one operation; true. False if off or a text (item untouched).
bool symmetryKeep(App *app, InkItem *item);
// The tools panel on its Symmetry page (the + menu's "Symmetry").
void appEditSymmetry(App *app);
// Layers (app_layers.c): each change one operation of the page, which undo takes back.
void layerTitle(const Layer *l, char *out, size_t size);  // Its name, or "Layer <id + 1>".
void canvasLayerChoose(App *app, int step);  // The active one: up (1) or down (-1).
void canvasLayerNew(App *app);               // Above the active one, and active.
void canvasLayerDelete(App *app);
void canvasLayerMove(App *app, int by);
void canvasLayerToggle(App *app);            // Shown or hidden.
void canvasLayerOpacity(App *app, int step);
void canvasLayerRename(App *app);
bool canvasLayerHidden(const App *app);      // The active one is.
void appEditLayers(App *app);
// The layer drawn on, from the strip or ZL and the d-pad: above (1) or below (-1); it lets go of what the lasso chose.
void canvasLayerStep(App *app, int step);
int appLayerRows(App *app, PanelRow *rows);
void appLayerActivate(App *app, int id, int step);
void canvasReload(App *app);  // Out of memory: the page is read again from its file.
bool canvasAddItem(App *app, InkItem *item);
// Some items erased and others in their place as one operation (ids and texts' boxes set here; the page takes
// the added items, or they're freed if it can't). False if nothing changed.
bool canvasReplace(App *app, const int64_t *erase, int erase_count, InkItem *add, int add_count);
// The lasso (app_lasso.c): page units. Moves and scales are one replacing operation each, undone as one.
void lassoBegin(App *app, float x, float y);
void lassoMove(App *app, float x, float y);
void lassoEnd(App *app);
void lassoCancel(App *app);
void lassoClear(App *app);   // Nothing chosen.
void lassoDelete(App *app);  // What's chosen, erased.
void lassoChooseAll(App *app);  // Everything shown on the active layer.
// What's chosen moved by steps (-1, 0, 1) of 10 layout pixels, or of a cell on pixel paper (the d-pad).
void lassoNudge(App *app, int x, int y);
int lassoChosen(App *app);    // How many are chosen.
InkBox lassoBox(App *app);    // Their box, as they are on the page.
bool lassoCanScale(App *app); // Cells of a pixel paper only move.
// While what's chosen is dragged: the scale around (ox, oy), then the move, to show them with (lasso.h).
bool lassoShown(App *app, float *ox, float *oy, float *scale, float *dx, float *dy);
// The text tool (app_text.c): page units.
void textBegin(App *app, float x, float y);
void textMove(App *app, float x, float y);
void textEnd(App *app);
void textCancel(App *app);
// The chosen text takes the tool's color and size, or goes.
void textRestyle(App *app);
void textDelete(App *app);
void textEditChosen(App *app);  // Its words with the keyboard.
// The chosen text (NULL none); the one being moved (NULL none) and how far, units.
const InkItem *textChosen(App *app);
const InkItem *textMoving(App *app, float *dx, float *dy);

// The + menu, and the panels (app_menu.c, app_panels.c).
void appOpenMenu(App *app);
int appMenuRows(const App *app, MenuItem *out);
bool appMenuIsGroup(MenuItem item);
bool appMenuOpensPage(MenuItem item);  // A group, or a panel's page: drawn with an arrow.
void appMenuReturn(App *app);          // Back to the + menu's page and row a tools page came from.
void appMenuButtons(App *app, uint64_t pressed);
void appMenuChosen(App *app, MenuItem item);
void appMenuBack(App *app);
void appExitButtons(App *app, uint64_t pressed);
void appConfirmButtons(App *app, uint64_t pressed);
void appConfirmChosen(App *app, bool yes);
int appPanelRows(App *app, PanelRow *rows);
const char *appPanelTitle(App *app);
int *appPanelCursor(App *app);
void appPanelActivate(App *app, int row, int dir);
void appPanelBack(App *app);
void appPanelButtons(App *app, uint64_t pressed);
void appPickButtons(App *app, uint64_t pressed);
void appPickChoose(App *app, int index);
void appNewNotebook(App *app);
