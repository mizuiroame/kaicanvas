// SPDX-License-Identifier: AGPL-3.0-or-later
// The page's layers on the canvas: the one drawn on (the active one), and
// each change as one operation of the page (pageSetLayers), saved as such and
// taken back by undo. Their panel is a page of the tools panel, as Symmetry's.
#include <stdio.h>
#include <string.h>

#include "app.h"
#include "keyboard_system.h"
#include "lang.h"

enum { R_LAYER = 1000, R_LAYER_SHOWN, R_LAYER_OPACITY, R_LAYER_NAME, R_LAYER_UP, R_LAYER_DOWN, R_LAYER_NEW,
       R_LAYER_DELETE };

void layerTitle(const Layer *l, char *out, size_t size)
{
    if (l->name[0])
        snprintf(out, size, "%s", l->name);
    else
        snprintf(out, size, T("Layer %d"), (int)l->id + 1);
}

// The layers become after, as one operation. False if they couldn't.
static bool changeLayers(App *app, const Layers *after)
{
    Canvas *c = &app->canvas;
    Layers before = c->page.layers;
    if (!canvasReady(app))
        return false;
    drawEnd(app);
    if (!pageSetLayers(&c->page, after, c->info.next_op)) {
        appNotice(app, NOTICE_ERROR, T("There isn't enough memory: the page is read again."));
        canvasReload(app);
        return false;
    }
    if (!saverSetLayers(c->page.id, &before, after, c->info.next_op, appNow()))
        canvasReload(app);
    c->info.next_op++;
    tilesForget(&c->tiles);
    return true;
}

void canvasLayerChoose(App *app, int step)
{
    Page *p = &app->canvas.page;
    int at = pageActiveIndex(p) + step;
    at = at < 0 ? 0 : at >= p->layers.count ? p->layers.count - 1 : at;
    p->active_layer = p->layers.at[at].id;
}

void canvasLayerStep(App *app, int step)
{
    Page *p = &app->canvas.page;
    int32_t was = p->active_layer;
    if (!canvasReady(app))
        return;
    canvasLayerChoose(app, step);
    if (p->active_layer != was)
        lassoClear(app);
}

void canvasLayerNew(App *app)
{
    Page *p = &app->canvas.page;
    Layers after = p->layers;
    int32_t id = pageNewLayerId(p);
    if (!layersInsertAbove(&after, pageActiveIndex(p), id)) {
        appNotice(app, NOTICE_INFO, T("A page can have 16 layers at most."));
        return;
    }
    if (changeLayers(app, &after))
        p->active_layer = id;
}

void canvasLayerDelete(App *app)
{
    Page *p = &app->canvas.page;
    Layers after = p->layers;
    int at = pageActiveIndex(p);
    if (!layersRemove(&after, at)) {
        appNotice(app, NOTICE_INFO, T("A page has one layer at least."));
        return;
    }
    if (changeLayers(app, &after))
        p->active_layer = p->layers.at[at > 0 ? at - 1 : 0].id;
}

void canvasLayerMove(App *app, int by)
{
    Page *p = &app->canvas.page;
    Layers after = p->layers;
    if (layersMove(&after, pageActiveIndex(p), by))
        changeLayers(app, &after);
}

void canvasLayerToggle(App *app)
{
    Page *p = &app->canvas.page;
    Layers after = p->layers;
    Layer *l = &after.at[pageActiveIndex(p)];
    l->hidden = !l->hidden;
    changeLayers(app, &after);
}

void canvasLayerOpacity(App *app, int step)
{
    Page *p = &app->canvas.page;
    Layers after = p->layers;
    Layer *l = &after.at[pageActiveIndex(p)];
    int v = l->opacity + step * LAYER_OPACITY_STEP;
    v = v < LAYER_OPACITY_STEP ? LAYER_OPACITY_STEP : v > 100 ? 100 : v;
    if (v == l->opacity)
        return;
    l->opacity = (uint8_t)v;
    changeLayers(app, &after);
}

void canvasLayerRename(App *app)
{
    Page *p = &app->canvas.page;
    Layers after = p->layers;
    Layer *l = &after.at[pageActiveIndex(p)];
    char was[LAYER_NAME_MAX], typed[LAYER_NAME_MAX * 2];
    layerTitle(l, was, sizeof(was));
    if (systemKeyboardInput(T("The layer's name"), was, typed, sizeof(typed), LAYER_NAME_MAX / 4) !=
        SYSTEM_KEYBOARD_OK)
        return;
    layersCleanName(typed, l->name, sizeof(l->name));
    changeLayers(app, &after);
}

bool canvasLayerHidden(const App *app)
{
    const Page *p = &app->canvas.page;
    return p->layers.at[pageActiveIndex(p)].hidden;
}

void appEditLayers(App *app)
{
    appOpenPanel(app, PANEL_TOOLS);
    app->tools_layers = true;
    app->rows_cursor = 0;
}

static PanelRow layerRow(int id, RowKind kind, const char *label, const char *value, bool is_name)
{
    PanelRow r = {.id = id, .kind = kind, .label = label, .value_is_name = is_name};
    snprintf(r.value, sizeof(r.value), "%.*s", (int)sizeof(r.value) - 1, value ? value : "");
    return r;
}

int appLayerRows(App *app, PanelRow *rows)
{
    const Page *p = &app->canvas.page;
    int at = pageActiveIndex(p), n = 0;
    const Layer *l = &p->layers.at[at];
    char title[LAYER_NAME_MAX + 32], name[LAYER_NAME_MAX], percent[16];
    layerTitle(l, name, sizeof(name));
    snprintf(title, sizeof(title), T("%s (%d of %d)"), name, at + 1, p->layers.count);
    snprintf(percent, sizeof(percent), "%d%%", l->opacity);
    rows[n++] = layerRow(R_LAYER, ROW_STEP, N_("Layer"), title, false);
    rows[n++] = layerRow(R_LAYER_SHOWN, ROW_STEP, N_("Shown"), l->hidden ? N_("Off") : N_("On"), true);
    rows[n++] = layerRow(R_LAYER_OPACITY, ROW_STEP, N_("Opacity"), percent, false);
    rows[n++] = layerRow(R_LAYER_NAME, ROW_PICK, N_("Name"), name, false);
    rows[n++] = layerRow(R_LAYER_NEW, ROW_ACTION, N_("New layer"), NULL, false);
    if (at + 1 < p->layers.count)
        rows[n++] = layerRow(R_LAYER_UP, ROW_ACTION, N_("Move it up"), NULL, false);
    if (at > 0)
        rows[n++] = layerRow(R_LAYER_DOWN, ROW_ACTION, N_("Move it down"), NULL, false);
    if (p->layers.count > 1)
        rows[n++] = layerRow(R_LAYER_DELETE, ROW_ACTION, N_("Delete this layer"), NULL, false);
    return n;
}

void appLayerActivate(App *app, int id, int step)
{
    switch (id) {
    case R_LAYER:
        canvasLayerChoose(app, step);
        break;
    case R_LAYER_SHOWN:
        canvasLayerToggle(app);
        break;
    case R_LAYER_OPACITY:
        canvasLayerOpacity(app, step);
        break;
    case R_LAYER_NAME:
        canvasLayerRename(app);
        break;
    case R_LAYER_NEW:
        canvasLayerNew(app);
        break;
    case R_LAYER_UP:
    case R_LAYER_DOWN:
        canvasLayerMove(app, id == R_LAYER_UP ? 1 : -1);
        break;
    default:
        canvasLayerDelete(app);
        break;
    }
}
