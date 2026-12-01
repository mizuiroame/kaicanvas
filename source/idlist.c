// SPDX-License-Identifier: AGPL-3.0-or-later
#include "idlist.h"

#include <stdlib.h>

static void put(uint8_t *out, uint64_t v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        out[i] = (uint8_t)(v >> (8 * i));
}

static uint64_t get(const uint8_t *in, int bytes)
{
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++)
        v |= (uint64_t)in[i] << (8 * i);
    return v;
}

int idListEncode(const int64_t *ids, int count, uint8_t *out)
{
    put(out, (uint64_t)count, 4);
    for (int i = 0; i < count; i++)
        put(out + 4 + i * 8, (uint64_t)ids[i], 8);
    return ID_LIST_ENCODED_MAX(count);
}

int64_t *idListDecode(const uint8_t *data, int size, int *count)
{
    uint64_t n = data && size >= 4 ? get(data, 4) : 0;
    if (n < 1 || n > ID_LIST_MAX || size != ID_LIST_ENCODED_MAX((int)n))
        return NULL;
    int64_t *ids = malloc((size_t)n * sizeof(*ids));
    for (uint64_t i = 0; ids && i < n; i++) {
        ids[i] = (int64_t)get(data + 4 + i * 8, 8);
        if (ids[i] < 1) {
            free(ids);
            return NULL;
        }
    }
    if (ids)
        *count = (int)n;
    return ids;
}
