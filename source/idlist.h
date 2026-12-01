// SPDX-License-Identifier: AGPL-3.0-or-later
// A list of ids as saved in the history: how many, then 8 bytes each (little endian).
#pragma once

#include <stdint.h>

#define ID_LIST_MAX 50000
#define ID_LIST_ENCODED_MAX(count) (4 + (count) * 8)

// Returns the bytes written to out.
int idListEncode(const int64_t *ids, int count, uint8_t *out);
// NULL if it isn't a list of 1 to ID_LIST_MAX ids, all above 0 (free it otherwise).
int64_t *idListDecode(const uint8_t *data, int size, int *count);
