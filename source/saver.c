// SPDX-License-Identifier: AGPL-3.0-or-later
// The saver's thread and its two queues (jobs in, results out), under one
// lock. What each job does is in saver_jobs.c.
#include "saver.h"

#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "applog.h"
#include "saver_private.h"

#define STACK_SIZE (256 * 1024)
#define STOP_TRIES 3
#define SLICE_MS 20

static pthread_t g_thread;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_wake = PTHREAD_COND_INITIALIZER;
static Job *g_jobs, **g_jobs_end = &g_jobs;                // Under g_lock.
static ResultNode *g_results, **g_results_end = &g_results;  // Under g_lock.
static bool g_running, g_stopping, g_flush, g_lost;        // Under g_lock.
static SaverState g_state;                                 // Under g_lock.

static uint64_t nowMs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

void jobFree(Job *j)
{
    inkItemFree(&j->item);
    for (int i = 0; i < j->item_count; i++)
        inkItemFree(&j->items[i]);
    free(j->items);
    free(j->ids);
    free(j->layers);
    free(j);
}

bool saverPush(Job *j)
{
    if (!j)
        return false;
    j->next = NULL;
    pthread_mutex_lock(&g_lock);
    bool ok = g_running && !g_stopping;
    if (ok) {
        *g_jobs_end = j;
        g_jobs_end = &j->next;
        if (jobIsChange(j->kind) && g_state == SAVER_ALL_SAVED)
            g_state = SAVER_SAVING;
        pthread_cond_signal(&g_wake);
    }
    pthread_mutex_unlock(&g_lock);
    if (!ok)
        jobFree(j);
    return ok;
}

void saverGive(ResultNode *r)
{
    if (!r)
        return;
    r->next = NULL;
    pthread_mutex_lock(&g_lock);
    *g_results_end = r;
    g_results_end = &r->next;
    pthread_mutex_unlock(&g_lock);
}

bool saverPoll(SaverResult *out)
{
    pthread_mutex_lock(&g_lock);
    ResultNode *r = g_results;
    if (r) {
        g_results = r->next;
        if (!g_results)
            g_results_end = &g_results;
    }
    pthread_mutex_unlock(&g_lock);
    if (!r)
        return false;
    *out = r->result;
    free(r);
    return true;
}

void saverResultFree(SaverResult *r)
{
    notebookInfoFree(&r->info);
    pageFree(&r->page);
    libraryListFree(&r->list);
}

SaverState saverState(void)
{
    pthread_mutex_lock(&g_lock);
    SaverState s = g_state;
    pthread_mutex_unlock(&g_lock);
    return s;
}

void saverFlush(void)
{
    pthread_mutex_lock(&g_lock);
    g_flush = true;
    pthread_cond_signal(&g_wake);
    pthread_mutex_unlock(&g_lock);
}

// --- The thread ---

// Waits until then, or until there's something that can't wait: the end, a flush or a job that isn't a change
// (those two do wait after a failure: what failed goes before them anyway).
static void waitForGroup(uint64_t until, bool failed)
{
    for (;;) {
        pthread_mutex_lock(&g_lock);
        bool hurry = g_stopping || (g_flush && !failed);
        for (const Job *j = g_jobs; j && !hurry && !failed; j = j->next)
            hurry = !jobIsChange(j->kind);
        pthread_mutex_unlock(&g_lock);
        if (hurry || nowMs() >= until)
            return;
        struct timespec slice = {0, SLICE_MS * 1000000L};
        nanosleep(&slice, NULL);
    }
}

// The jobs waiting, taken from the queue: the changes at its front, or its first job if it isn't one.
static Job *takeJobs(bool *changes)
{
    pthread_mutex_lock(&g_lock);
    while (!g_jobs && !g_stopping)
        pthread_cond_wait(&g_wake, &g_lock);
    Job *first = g_jobs, *last = first;
    *changes = first && jobIsChange(first->kind);
    while (*changes && last->next && jobIsChange(last->next->kind))
        last = last->next;
    if (first) {
        g_jobs = last->next;
        last->next = NULL;
        if (!g_jobs)
            g_jobs_end = &g_jobs;
    }
    g_flush = false;
    pthread_mutex_unlock(&g_lock);
    return first;
}

// The changes not saved yet go back to the front of the queue, as they were.
static void putBack(Job *first)
{
    Job *last = first;
    while (last->next)
        last = last->next;
    pthread_mutex_lock(&g_lock);
    last->next = g_jobs;
    if (!g_jobs)
        g_jobs_end = &last->next;
    g_jobs = first;
    pthread_mutex_unlock(&g_lock);
}

static void freeAll(Job *j)
{
    while (j) {
        Job *next = j->next;
        jobFree(j);
        j = next;
    }
}

// After a save: the state shown, and a result when it starts or stops failing.
static void saveDone(StoreError error)
{
    pthread_mutex_lock(&g_lock);
    SaverState before = g_state;
    bool more = false;
    for (const Job *j = g_jobs; j && !more; j = j->next)
        more = jobIsChange(j->kind);
    g_state = error != STORE_OK ? SAVER_ERROR : more ? SAVER_SAVING : SAVER_ALL_SAVED;
    pthread_mutex_unlock(&g_lock);
    if (error != STORE_OK && before != SAVER_ERROR)
        saverGiveSimple(SAVER_FAILING, error, "");
    else if (error == STORE_OK && before == SAVER_ERROR)
        saverGiveSimple(SAVER_SAVED, STORE_OK, "");
}

static bool stopping(void)
{
    pthread_mutex_lock(&g_lock);
    bool s = g_stopping;
    pthread_mutex_unlock(&g_lock);
    return s;
}

static void *saverMain(void *arg)
{
    (void)arg;
    uint64_t next_save = 0;
    int tries = 0;
    bool failed = false;
    for (;;) {
        waitForGroup(next_save, failed);
        bool changes;
        Job *j = takeJobs(&changes);
        if (!j)
            break;  // Stopping, and nothing left.
        if (!changes) {
            jobRun(j);
            jobFree(j);
            continue;
        }
        StoreError error = jobsSave(j);
        saveDone(error);
        failed = error != STORE_OK;
        next_save = nowMs() + (error == STORE_OK ? SAVER_GROUP_MS : SAVER_RETRY_MS);
        if (error == STORE_OK) {
            freeAll(j);
            tries = 0;
        } else if (stopping() && ++tries >= STOP_TRIES) {
            freeAll(j);
            pthread_mutex_lock(&g_lock);
            g_lost = true;
            pthread_mutex_unlock(&g_lock);
        } else {
            putBack(j);
        }
    }
    jobsEnd();
    return NULL;
}

bool saverStart(const char *folder)
{
    jobsBegin(folder);
    g_stopping = g_flush = g_lost = false;
    g_state = SAVER_ALL_SAVED;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, STACK_SIZE);
    g_running = true;
    if (pthread_create(&g_thread, &attr, saverMain, NULL) != 0)
        g_running = false;
    pthread_attr_destroy(&attr);
    return g_running;
}

bool saverStop(void)
{
    if (!g_running)
        return true;
    pthread_mutex_lock(&g_lock);
    g_stopping = true;
    pthread_cond_signal(&g_wake);
    pthread_mutex_unlock(&g_lock);
    pthread_join(g_thread, NULL);
    g_running = false;
    SaverResult r;
    while (saverPoll(&r))
        saverResultFree(&r);
    if (g_lost)
        appLog("saver: some changes couldn't be saved");
    return !g_lost;
}
