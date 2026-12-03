// SPDX-License-Identifier: AGPL-3.0-or-later
#include "layers.h"

#include <string.h>

#define LAYERS_CODEC_VERSION 1

void layersDefault(Layers *l)
{
    memset(l, 0, sizeof(*l));
    l->count = 1;
    l->at[0].opacity = 100;
}

bool layersAreDefault(const Layers *l)
{
    return l->count == 1 && l->at[0].id == 0 && l->at[0].opacity == 100 && !l->at[0].hidden && !l->at[0].name[0];
}

int layersFind(const Layers *l, int32_t id)
{
    for (int i = 0; i < l->count; i++)
        if (l->at[i].id == id)
            return i;
    return -1;
}

bool layersInsertAbove(Layers *l, int index, int32_t id)
{
    if (l->count >= LAYERS_MAX || index < -1 || index >= l->count || id < 0 || id > LAYER_ID_MAX ||
        layersFind(l, id) >= 0)
        return false;
    int at = index + 1;
    memmove(&l->at[at + 1], &l->at[at], (size_t)(l->count - at) * sizeof(Layer));
    l->at[at] = (Layer){.id = id, .opacity = 100};
    l->count++;
    return true;
}

bool layersRemove(Layers *l, int index)
{
    if (l->count < 2 || index < 0 || index >= l->count)
        return false;
    memmove(&l->at[index], &l->at[index + 1], (size_t)(l->count - index - 1) * sizeof(Layer));
    l->count--;
    return true;
}

bool layersMove(Layers *l, int index, int by)
{
    int to = index + (by > 0 ? 1 : -1);
    if (index < 0 || index >= l->count || to < 0 || to >= l->count)
        return false;
    Layer a = l->at[index];
    l->at[index] = l->at[to];
    l->at[to] = a;
    return true;
}

// Bytes of the UTF-8 character at p (whole, not a control character), 0 if it isn't one.
static size_t characterAt(const unsigned char *p)
{
    size_t len = *p < 0x80 ? 1 : *p >= 0xF5 ? 0 : *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC2 ? 2 : 0;
    for (size_t i = 1; i < len; i++)
        if ((p[i] & 0xC0) != 0x80)
            return 0;
    return len == 1 && (*p < 0x20 || *p == 0x7F) ? 0 : len;
}

void layersCleanName(const char *in, char *out, size_t size)
{
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p;) {
        size_t len = characterAt(p);
        if (len == 0) {
            p++;
            continue;
        }
        if (n + len >= size)
            break;
        memcpy(out + n, p, len);
        n += len;
        p += len;
    }
    out[n] = 0;
}

int layersEncode(const Layers *l, uint8_t *out)
{
    int n = 0;
    out[n++] = LAYERS_CODEC_VERSION;
    out[n++] = (uint8_t)l->count;
    for (int i = 0; i < l->count; i++) {
        const Layer *a = &l->at[i];
        size_t len = strnlen(a->name, LAYER_NAME_MAX - 1);
        out[n++] = (uint8_t)(a->id & 0xFF);
        out[n++] = (uint8_t)(a->id >> 8 & 0xFF);
        out[n++] = a->opacity;
        out[n++] = a->hidden;
        out[n++] = (uint8_t)len;
        memcpy(out + n, a->name, len);
        n += (int)len;
    }
    return n;
}

// One layer from data at *at; false if it isn't sane.
static bool decodeLayer(const uint8_t *data, int size, int *at, Layer *out)
{
    if (*at + 5 > size)
        return false;
    const uint8_t *p = data + *at;
    int len = p[4];
    *out = (Layer){.id = p[0] | p[1] << 8, .opacity = p[2], .hidden = p[3] == 1};
    if (p[2] > 100 || p[3] > 1 || len >= LAYER_NAME_MAX || *at + 5 + len > size)
        return false;
    memcpy(out->name, p + 5, (size_t)len);
    out->name[len] = 0;
    char clean[LAYER_NAME_MAX];
    layersCleanName(out->name, clean, sizeof(clean));
    *at += 5 + len;
    return !strcmp(clean, out->name);
}

bool layersDecode(const uint8_t *data, int size, Layers *out)
{
    memset(out, 0, sizeof(*out));
    if (!data || size < 2 || data[0] != LAYERS_CODEC_VERSION || data[1] < 1 || data[1] > LAYERS_MAX)
        return false;
    int at = 2;
    for (int i = 0; i < data[1]; i++) {
        Layer a;
        if (!decodeLayer(data, size, &at, &a) || layersFind(out, a.id) >= 0)
            return false;
        out->at[out->count++] = a;
    }
    return at == size;
}
