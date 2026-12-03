// SPDX-License-Identifier: AGPL-3.0-or-later
// A page's layers (format 4 on): bottom first, each with an id that its
// items keep (items.layer), a name, whether it's shown and its opacity. A
// page without them has one: id 0, shown, at 100 %. Pure: no files, no drawing.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LAYERS_MAX 16
#define LAYER_NAME_MAX 48     // Bytes of UTF-8, its end included.
#define LAYER_ID_MAX 0xFFFF
#define LAYER_OPACITY_STEP 10  // Percent.
#define LAYERS_ENCODED_MAX (2 + LAYERS_MAX * (5 + LAYER_NAME_MAX))

typedef struct {
    int32_t id;
    uint8_t opacity;  // Percent: 0 to 100.
    bool hidden;
    char name[LAYER_NAME_MAX];  // "" until it's named: shown as "Layer <id + 1>".
} Layer;

typedef struct {
    Layer at[LAYERS_MAX];  // Bottom first.
    int count;             // 1 at least.
} Layers;

// The one layer of a page that has none of its own.
void layersDefault(Layers *l);
bool layersAreDefault(const Layers *l);
// The layer's place, -1 if there's none with that id.
int layersFind(const Layers *l, int32_t id);
// A new layer, id, above the one at index (shown, at 100 %). False if there are LAYERS_MAX.
bool layersInsertAbove(Layers *l, int index, int32_t id);
// False if it's the last one.
bool layersRemove(Layers *l, int index);
// One place up (by 1) or down (by -1). False if it's already at that end.
bool layersMove(Layers *l, int index, int by);
// Text that is whole UTF-8 characters without control characters, cut to fit a name.
void layersCleanName(const char *in, char *out, size_t size);
// Saved form: LAYERS_ENCODED_MAX bytes at most; how many.
int layersEncode(const Layers *l, uint8_t *out);
// False if the data isn't a sane list of layers (it's never trusted).
bool layersDecode(const uint8_t *data, int size, Layers *out);
