// SPDX-License-Identifier: AGPL-3.0-or-later
// The tests' SD card: every file operation of the code under test (linked
// with --wrap) comes through here. It can record them, to make again the card as a
// power cut at any moment would leave it; fail them, as a full card does; and, as
// the console's does, it refuses to open a file that's already open for writing.
#pragma once

#include <stdbool.h>
#include <stddef.h>

// Records what's done to files under folder, from now on.
void cutRecord(const char *folder);
// The recorded operations end here; they stay for cutReplay.
void cutStop(void);
void cutForget(void);
int cutCount(void);

typedef enum {
    CUT_ALL,        // Everything done before the cut reached the card.
    CUT_SYNCED,     // Only what was flushed (fsync) did.
    CUT_RANDOM,     // Of what wasn't flushed, some writes did, whole or in part (512-byte sectors), in any order.
    CUT_NEW_LOST,   // As CUT_RANDOM, with 4096-byte sectors; and files never flushed don't exist.
    CUT_NAMES_LOST, // As CUT_SYNCED, and the removes and renames after the last flush of any file didn't.
    CUT_VARIANTS,
} CutVariant;

// Makes in folder (emptied before) the files as after a cut before operation number `count`.
void cutReplay(int count, CutVariant variant, unsigned seed, const char *folder);

// From now on writes fail with "no space" after these many bytes more (-1: never).
void cutFullAfter(long bytes);
// The next flushes fail.
void cutFailSync(bool fail);
// Times a file open for writing was opened again (and refused).
int cutDoubleOpens(void);
// Removes everything in a folder (and the folders in it).
void cutClean(const char *folder);
