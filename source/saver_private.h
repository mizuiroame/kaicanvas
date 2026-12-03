// SPDX-License-Identifier: AGPL-3.0-or-later
// Shared by saver.c (the thread and its queues) and saver_jobs.c (what the jobs do).
#pragma once

#include "saver.h"

typedef enum {
    // Changes to the open notebook: saved together.
    JOB_ADD,
    JOB_ERASE,
    JOB_REPLACE,
    JOB_UNDO,
    JOB_REDO,
    JOB_ADD_PAGE,
    JOB_DELETE_PAGE,
    JOB_PAPER,
    JOB_TITLE,
    JOB_LAYERS,
    JOB_LAST_PAGE,
    JOB_LAST_CHANGE = JOB_LAST_PAGE,
    // The rest, one by one.
    JOB_OPEN,
    JOB_LOAD_PAGE,
    JOB_CLOSE,
    JOB_SCAN,
    JOB_CREATE,
    JOB_TRASH,
    JOB_UNTRASH,
    JOB_DELETE,
    JOB_DUPLICATE,
    JOB_RENAME,
    JOB_RESTORE,
    JOB_EXPORT,
    JOB_EXPORT_PDF,
} JobKind;

typedef struct Job {
    struct Job *next;
    JobKind kind;
    int64_t page, op, now;
    InkItem item;
    int64_t *ids;
    int count;
    InkItem *items;  // JOB_REPLACE: those added.
    int item_count;
    int position, w, h;
    Paper paper;
    PageSize size;
    bool trash;
    bool guides;  // Exports: the paper's guides drawn.
    Layers *layers;  // JOB_LAYERS: before and after.
    char name[LIBRARY_NAME_MAX];
    char title[STORE_TITLE_MAX];
} Job;

typedef struct ResultNode {
    struct ResultNode *next;
    SaverResult result;
} ResultNode;

static inline bool jobIsChange(JobKind kind)
{
    return kind <= JOB_LAST_CHANGE;
}

// saver.c: the queues. saverPush takes the job (NULL: false); saverGive takes the result.
bool saverPush(Job *j);
void saverGive(ResultNode *r);
void saverGiveSimple(SaverResultKind kind, StoreError error, const char *name);
void jobFree(Job *j);

// saver_jobs.c: on the thread.
void jobsBegin(const char *folder);
void jobsEnd(void);
// Saves a list of changes, all or none.
StoreError jobsSave(const Job *first);
void jobRun(const Job *j);
