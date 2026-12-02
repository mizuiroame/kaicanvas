// SPDX-License-Identifier: AGPL-3.0-or-later
// Small files written so that a power cut can't lose both the old and the new
// one: into <path>.part, flushed to the card, then put in place (the console's
// SD card can't rename onto an existing file, so for a moment only the .part is there).
#pragma once

#include <stdbool.h>
#include <stddef.h>

// A whole file of at most max bytes, with a 0 after it (free it), or NULL.
char *fileRead(const char *path, size_t max, size_t *size);
bool fileReplace(const char *path, const void *data, size_t size);
// The same for a file written in pieces (a PDF): begin, write, end (or abort, which leaves the old file).
typedef struct FileOut FileOut;
FileOut *fileOutBegin(const char *path);  // NULL if the .part can't be made.
bool fileOutWrite(FileOut *f, const void *data, size_t size);
size_t fileOutSize(const FileOut *f);     // Bytes written so far.
bool fileOutEnd(FileOut *f);              // False (and nothing in place) if any write failed.
void fileOutAbort(FileOut *f);
// At the start: if path isn't there but its .part is, whole (it ends with marker), the .part is put in place.
// A .part that isn't needed is removed. False only if there's neither.
bool fileRecover(const char *path, const char *marker);
// Copies a closed file, flushed, through to.part.
bool fileCopy(const char *from, const char *to);
bool fileExists(const char *path);
// Removes a file; true if it isn't there after.
bool fileRemove(const char *path);
