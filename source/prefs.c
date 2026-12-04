// SPDX-License-Identifier: AGPL-3.0-or-later
#include "prefs.h"
#include "pagesize.h"
#include "brush.h"
#include "shape.h"
#include "symmetry.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fileio.h"
#include "inktools.h"
#include "theme.h"

#define FILE_MAX (64 * 1024)
#define MARKER "# end\n"  // The last line: the file is whole.

typedef struct {
    const char *key;
    int *value;
    bool *flag;  // One or the other.
    int max;
} Number;

#define NUMBERS 19

static void numbersOf(Prefs *p, Number out[NUMBERS])
{
    const Number list[NUMBERS] = {
        {"new_w", &p->new_w, NULL, PAGE_SIZE_MAX},
        {"new_paper", (int *)&p->new_paper, NULL, PAPER_CELLS_BASE + PIXEL_CELL_MAX},
        {"sort_by_name", NULL, &p->sort_by_name, 1},
        {"smoothing", &p->smoothing, NULL, PREFS_SMOOTHING_STEPS - 1},
        {"speed_width", NULL, &p->speed_width, 1},
        {"hand_zone", &p->hand_zone, NULL, PREFS_HAND_STEPS - 1},
        {"finger_pans", NULL, &p->finger_pans, 1},
        {"cursor_speed", &p->cursor_speed, NULL, PREFS_SPEED_STEPS - 1},
        {"mouse", NULL, &p->mouse, 1},
        {"mouse_speed", &p->mouse_speed, NULL, PREFS_SPEED_STEPS - 1},
        {"accent", &p->accent, NULL, THEME_ACCENT_COUNT - 1},
        {"background_blur", &p->background_blur, NULL, BLUR_COUNT - 1},
        {"clock_24h", NULL, &p->clock_24h, 1},
        {"toolbar_right", NULL, &p->toolbar_right, 1},
        {"canvas_help", NULL, &p->canvas_help, 1},
        {"tool", &p->tool, NULL, TOOL_COUNT - 1},
        {"pen_color", &p->pen_color, NULL, TOOL_COLORS - 1},
        {"marker_color", &p->marker_color, NULL, TOOL_COLORS - 1},
        {"pen_width", &p->pen_width, NULL, TOOL_WIDTHS - 1},
    };
    memcpy(out, list, sizeof(list));
}

#define EXTRAS 13

static void extrasOf(Prefs *p, Number out[EXTRAS])
{
    out[0] = (Number){"marker_width", &p->marker_width, NULL, TOOL_WIDTHS - 1};
    out[1] = (Number){"eraser_width", &p->eraser_width, NULL, TOOL_WIDTHS - 1};
    out[2] = (Number){"update_check", NULL, &p->update_check, 1};
    out[3] = (Number){"text_color", &p->text_color, NULL, TOOL_COLORS - 1};
    out[4] = (Number){"text_size", &p->text_size, NULL, TOOL_WIDTHS - 1};
    out[5] = (Number){"shape", &p->shape, NULL, SHAPE_COUNT - 1};
    out[6] = (Number){"guides_hidden", NULL, &p->guides_hidden, 1};
    out[7] = (Number){"export_guides", NULL, &p->export_guides, 1};
    out[8] = (Number){"eraser_cuts", NULL, &p->eraser_cuts, 1};
    out[9] = (Number){"symmetry", &p->symmetry, NULL, SYMMETRY_COUNT - 1};
    out[10] = (Number){"brush", &p->brush, NULL, BRUSH_COUNT - 1};
    out[11] = (Number){"new_h", &p->new_h, NULL, PAGE_SIZE_MAX};
    out[12] = (Number){"new_keep", NULL, &p->new_keep, 1};
}

// The palette's colors changed by hand (inktools.h's TOOL_CUSTOM | 0xRRGGBB, or 0).
#define CUSTOMS (2 * TOOL_COLORS)
#define ALL (NUMBERS + EXTRAS + CUSTOMS)

static void customsOf(Prefs *p, Number out[CUSTOMS])
{
    static const char *const KEYS[CUSTOMS] = {
        "pen_custom_0",    "pen_custom_1",    "pen_custom_2",    "pen_custom_3",    "pen_custom_4",    "pen_custom_5",
        "pen_custom_6",    "pen_custom_7",    "marker_custom_0", "marker_custom_1", "marker_custom_2", "marker_custom_3",
        "marker_custom_4", "marker_custom_5", "marker_custom_6", "marker_custom_7"};
    for (int i = 0; i < CUSTOMS; i++)
        out[i] = (Number){KEYS[i], i < TOOL_COLORS ? &p->pen_custom[i] : &p->marker_custom[i - TOOL_COLORS], NULL,
                          TOOL_CUSTOM | 0xFFFFFF};
}

static void allOf(Prefs *p, Number out[ALL])
{
    numbersOf(p, out);
    extrasOf(p, out + NUMBERS);
    customsOf(p, out + NUMBERS + EXTRAS);
}

void prefsDefaults(Prefs *p)
{
    memset(p, 0, sizeof(*p));
    pageDimensions(SIZE_SCREEN, &p->new_w, &p->new_h);
    p->new_paper = PAPER_PLAIN;  // Blank: the owner didn't find it.
    p->smoothing = 2;
    p->speed_width = true;
    p->cursor_speed = 2;
    p->mouse_speed = 2;
    p->background_blur = BLUR_MEDIUM;
    p->clock_24h = true;
    p->canvas_help = true;
    p->pen_width = 3;
    p->marker_width = 3;
    p->eraser_width = 3;
    p->text_size = 2;
    p->update_check = true;
    p->export_guides = true;
    snprintf(p->language, sizeof(p->language), "en");
}

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t')
        s++;
    size_t n = strlen(s);
    while (n > 0 && strchr(" \t\r\n", s[n - 1]))
        s[--n] = 0;
    return s;
}

static void text(const char *value, char *out, size_t size)
{
    if (strlen(value) < size && !strpbrk(value, "/\\"))
        snprintf(out, size, "%s", value);
}

static void setNumber(const Number *list, int count, const char *key, const char *value)
{
    for (int i = 0; i < count; i++) {
        if (strcmp(list[i].key, key))
            continue;
        char *end;
        long v = strtol(value, &end, 10);
        if (end == value || *end || v < 0 || v > list[i].max)
            return;
        if (list[i].flag)
            *list[i].flag = v != 0;
        else
            *list[i].value = (int)v;
    }
}

static void oldSize(Prefs *p, const char *value)
{
    char *end;
    long v = strtol(value, &end, 10);
    if (end != value && !*end && v >= 0 && v < SIZE_COUNT)
        pageDimensions((PageSize)v, &p->new_w, &p->new_h);
}

// What was read that can't be: the default instead.
static void sanitize(Prefs *p)
{
    if (p->new_w < pageUnits(PAGE_PX_MIN) || p->new_w > pageUnits(PAGE_PX_MAX) || p->new_h < pageUnits(PAGE_PX_MIN) ||
        p->new_h > pageUnits(PAGE_PX_MAX))
        pageDimensions(SIZE_SCREEN, &p->new_w, &p->new_h);
    if (!paperValid(p->new_paper))
        p->new_paper = PAPER_PLAIN;
}

static void setLine(Prefs *p, char *line)
{
    char *eq = strchr(line, '=');
    if (line[0] == '#' || !eq)
        return;
    *eq = 0;
    const char *key = trim(line), *value = trim(eq + 1);
    Number numbers[ALL];
    allOf(p, numbers);
    if (!strcmp(key, "language"))
        text(value, p->language, sizeof(p->language));
    else if (!strcmp(key, "background"))
        text(value, p->background, sizeof(p->background));
    else if (!strcmp(key, "update_checked"))
        p->update_checked = strtoll(value, NULL, 10);
    else if (!strcmp(key, "update_tag"))
        text(value, p->update_tag, sizeof(p->update_tag));
    else if (!strcmp(key, "new_size"))  // KaiCanvas 1.0's: one of three sizes.
        oldSize(p, value);
    else
        setNumber(numbers, ALL, key, value);
}

bool prefsLoad(Prefs *p, const char *file)
{
    if (!fileRecover(file, MARKER))
        return true;  // None yet.
    size_t size = 0;
    char *data = fileRead(file, FILE_MAX, &size);
    if (!data)
        return false;
    char *rest = data;
    for (char *line; (line = strsep(&rest, "\n")) != NULL;)
        setLine(p, line);
    free(data);
    sanitize(p);
    return true;
}

bool prefsSave(const Prefs *p, const char *file)
{
    Prefs copy = *p;
    Number numbers[ALL];
    allOf(&copy, numbers);
    char out[4096];
    int n = snprintf(out, sizeof(out), "# KaiCanvas' settings\nlanguage = %s\nbackground = %s\n", p->language,
                     p->background);
    n += snprintf(out + n, sizeof(out) - (size_t)n, "update_checked = %lld\nupdate_tag = %s\n", p->update_checked,
                  p->update_tag);
    for (int i = 0; i < ALL; i++)
        n += snprintf(out + n, sizeof(out) - (size_t)n, "%s = %d\n", numbers[i].key,
                      numbers[i].flag ? *numbers[i].flag : *numbers[i].value);
    n += snprintf(out + n, sizeof(out) - (size_t)n, MARKER);
    return fileReplace(file, out, (size_t)n);
}
