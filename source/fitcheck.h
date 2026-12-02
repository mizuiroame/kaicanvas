// SPDX-License-Identifier: AGPL-3.0-or-later
// Texts that didn't fit where they're drawn: cut with an ellipsis, past the
// lines a paragraph has, or past the screen's edge. Noted as they're drawn,
// so that the preview can fail on a translation too long for its place.
#pragma once

#define FIT_NOTES_MAX 16
#define FIT_TEXT_MAX 160

void fitNote(const char *text);
// The texts noted since the last call (at most FIT_NOTES_MAX), and forgets them.
int fitTake(char out[FIT_NOTES_MAX][FIT_TEXT_MAX]);
