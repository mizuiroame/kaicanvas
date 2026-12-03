// SPDX-License-Identifier: AGPL-3.0-or-later
// The text tool. A tap on the page where there's no text writes a new one
// there with the console's keyboard (lines with its return key); a tap on a
// text chooses it (its frame shows; the tool's color and size go to it), a tap
// on the chosen one edits its words, and dragging a text moves it. Erasing all
// its words takes it away. Every change is one step to undo.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "inktext.h"
#include "keyboard_system.h"
#include "lang.h"

#define TEXT_REACH 10.0f  // Layout pixels around a text that still touch it.
#define TEXT_DRAG 8.0f    // Layout pixels a finger goes before it's moving the text.
#define TEXT_TYPED_MAX (INK_TEXT_BYTES_MAX / 4)  // Characters the keyboard takes.

const InkItem *textChosen(App *app)
{
    Canvas *c = &app->canvas;
    InkItem *item = c->text_id ? pageFind(&c->page, c->text_id) : NULL;
    if (item && pageShows(item) && item->kind == INK_TEXT && item->layer == c->page.active_layer)
        return item;
    c->text_id = 0;  // Undone or erased meanwhile.
    return NULL;
}

// The text shown on top at (x, y), units: 0 if there's none.
static int64_t textAt(App *app, float x, float y)
{
    const Canvas *c = &app->canvas;
    float reach = TEXT_REACH / fmaxf(c->view.scale, 1e-6f);
    for (int i = c->page.item_count - 1; i >= 0; i--) {
        const InkItem *item = &c->page.items[i];
        if (item->kind == INK_TEXT && pageShows(item) && item->layer == c->page.active_layer &&
            x >= (float)item->box.x0 - reach &&
            x <= (float)item->box.x1 + reach && y >= (float)item->box.y0 - reach && y <= (float)item->box.y1 + reach)
            return item->id;
    }
    return 0;
}

// What the keyboard gives, cleaned: false if it was cancelled or failed.
static bool typeWords(const char *now, char *out, size_t size)
{
    char typed[INK_TEXT_BYTES_MAX * 2];
    if (systemKeyboardInput(T("Text on the page"), now, typed, sizeof(typed), TEXT_TYPED_MAX) != SYSTEM_KEYBOARD_OK)
        return false;
    inkTextClean(typed, out, size);
    return true;
}

static InkItem newText(App *app, float x, float y, const char *words)
{
    InkItem item = {.kind = INK_TEXT, .color = toolColor(TOOL_TEXT, app->prefs.text_color),
                    .width = (uint16_t)toolWidth(TOOL_TEXT, app->prefs.text_size), .count = 1};
    item.points = malloc(sizeof(InkPoint));
    item.text = strdup(words);
    if (item.points)
        item.points[0] = (InkPoint){(int32_t)lroundf(x), (int32_t)lroundf(y), 0};
    return item;
}

static void writeNew(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    char words[INK_TEXT_BYTES_MAX + 1];
    if (x < 0 || y < 0 || x > (float)c->page.w || y > (float)c->page.h || !typeWords("", words, sizeof(words)) ||
        !words[0])
        return;
    InkItem item = newText(app, x, y, words);
    if (!item.points || !item.text) {
        inkItemFree(&item);
        return;
    }
    if (canvasAddItem(app, &item))
        c->text_id = c->info.next_item - 1;
}

// The chosen text in place of itself, changed: moved by dx, dy, with words (NULL: the same) and style.
static void changeChosen(App *app, float dx, float dy, const char *words, uint32_t color, int size)
{
    Canvas *c = &app->canvas;
    const InkItem *item = textChosen(app);
    InkItem changed;
    if (!item || !inkItemTransformed(&changed, item, 0, 0, 1, dx, dy))
        return;
    changed.color = color;
    changed.width = (uint16_t)size;
    char *copy = words ? strdup(words) : NULL;
    if (words && copy) {
        free(changed.text);
        changed.text = copy;
    }
    int64_t id = item->id;
    if (canvasReplace(app, &id, 1, &changed, 1))
        c->text_id = c->info.next_item - 1;
}

void textEditChosen(App *app)
{
    const InkItem *item = textChosen(app);
    char words[INK_TEXT_BYTES_MAX + 1];
    if (!item || !typeWords(item->text, words, sizeof(words)) || !strcmp(words, item->text))
        return;
    if (!words[0]) {
        textDelete(app);
        return;
    }
    changeChosen(app, 0, 0, words, item->color, item->width);
}

void textDelete(App *app)
{
    Canvas *c = &app->canvas;
    const InkItem *item = textChosen(app);
    if (!item)
        return;
    int64_t id = item->id;
    InkBox box = item->box;
    if (pageErase(&c->page, &id, 1, c->info.next_op)) {
        saverErase(c->page.id, &id, 1, c->info.next_op++, appNow());
        tilesStale(&c->tiles, box);
    }
    c->text_id = 0;
}

void textRestyle(App *app)
{
    const InkItem *item = app->prefs.tool == TOOL_TEXT ? textChosen(app) : NULL;
    uint32_t color = toolColor(TOOL_TEXT, app->prefs.text_color);
    int size = toolWidth(TOOL_TEXT, app->prefs.text_size);
    if (item && (item->color != color || item->width != size))
        changeChosen(app, 0, 0, NULL, color, size);
}

void textBegin(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    c->text_hit = textAt(app, x, y);
    c->text_x = x, c->text_y = y;
    c->text_dx = c->text_dy = 0;
    c->text_moved = false;
}

void textMove(App *app, float x, float y)
{
    Canvas *c = &app->canvas;
    c->text_dx = x - c->text_x, c->text_dy = y - c->text_y;
    float drag = TEXT_DRAG / fmaxf(c->view.scale, 1e-6f);
    if (c->text_hit && !c->text_moved && hypotf(c->text_dx, c->text_dy) >= drag) {
        c->text_moved = true;
        c->text_id = c->text_hit;  // The one being moved is chosen.
        InkItem *item = pageFind(&c->page, c->text_hit);
        if (item) {  // Shown where it goes instead, until it's let go.
            item->hidden = true;
            tilesStale(&c->tiles, item->box);
        }
    }
}

static void unhide(Canvas *c)
{
    InkItem *item = c->text_hit ? pageFind(&c->page, c->text_hit) : NULL;
    if (item && item->hidden) {
        item->hidden = false;
        tilesStale(&c->tiles, item->box);
    }
}

void textEnd(App *app)
{
    Canvas *c = &app->canvas;
    int64_t hit = c->text_hit;
    unhide(c);
    c->text_hit = 0;
    if (c->text_moved) {
        const InkItem *item = textChosen(app);
        if (item)
            changeChosen(app, c->text_dx, c->text_dy, NULL, item->color, item->width);
    } else if (hit && hit == c->text_id) {
        textEditChosen(app);
    } else if (hit) {
        c->text_id = hit;
    } else if (c->text_id) {
        c->text_id = 0;
    } else {
        writeNew(app, c->text_x, c->text_y);
    }
    c->text_moved = false;
}

void textCancel(App *app)
{
    Canvas *c = &app->canvas;
    unhide(c);
    c->text_hit = 0;
    c->text_moved = false;
}

const InkItem *textMoving(App *app, float *dx, float *dy)
{
    Canvas *c = &app->canvas;
    *dx = c->text_dx, *dy = c->text_dy;
    return c->stroke == STROKE_TEXT && c->text_moved && c->text_hit ? pageFind(&c->page, c->text_hit) : NULL;
}
