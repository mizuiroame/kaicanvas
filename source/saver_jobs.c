// SPDX-License-Identifier: AGPL-3.0-or-later
// What the saver's jobs do. The jobs are made on the app's thread; everything
// that touches g_store or the folder runs on the saver's.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "applog.h"
#include "inkcpu.h"
#include "pixel.h"
#include "measure.h"
#include "pdf.h"
#include "saver_private.h"

#define THUMB_W 256
#define THUMB_H 144

static char g_folder[LIBRARY_PATH_MAX];
static Store *g_store;
static char g_name[LIBRARY_NAME_MAX];
static bool g_thumb_stale;  // Something changed since the thumbnail was made.

// --- Results ---

static ResultNode *newResult(SaverResultKind kind, StoreError error, const char *name)
{
    ResultNode *r = calloc(1, sizeof(*r));
    if (!r) {
        appLog("saver: no memory for a result");
        return NULL;
    }
    r->result.kind = kind;
    r->result.error = error;
    snprintf(r->result.name, sizeof(r->result.name), "%s", name);
    return r;
}

void saverGiveSimple(SaverResultKind kind, StoreError error, const char *name)
{
    saverGive(newResult(kind, error, name));
}

// --- The changes ---

static bool apply(const Job *j)
{
    switch (j->kind) {
    case JOB_ADD:
        return storeAdd(g_store, j->page, &j->item, j->op);
    case JOB_ERASE:
        return storeErase(g_store, j->page, j->ids, j->count, j->op);
    case JOB_REPLACE:
        return j->count == 0 ? storeAddMany(g_store, j->page, j->items, j->item_count, j->op)
                             : storeReplace(g_store, j->page, j->ids, j->count, j->items, j->item_count, j->op);
    case JOB_UNDO:
        return storeUndo(g_store, j->page, j->op);
    case JOB_REDO:
        return storeRedo(g_store, j->page, j->op);
    case JOB_ADD_PAGE:
        return storeAddPage(g_store, j->page, j->position, j->w, j->h, j->paper);
    case JOB_DELETE_PAGE:
        return storeDeletePage(g_store, j->page);
    case JOB_PAPER:
        return storeSetPaper(g_store, j->page, j->paper);
    case JOB_TITLE:
        return storeSetTitle(g_store, j->title);
    case JOB_LAYERS:
        return storeSetLayers(g_store, j->page, &j->layers[0], &j->layers[1], j->op);
    default:
        return storeSetNumber(g_store, "last_page", j->page);
    }
}

StoreError jobsSave(const Job *first)
{
    if (!g_store) {
        appLog("saver: changes without an open notebook");
        return STORE_OK;  // Nowhere to save them: trying again wouldn't help.
    }
    uint64_t start = measureOn() ? measureNowUs() : 0;
    bool ok = storeBegin(g_store);
    int64_t now = 0;
    for (const Job *j = first; ok && j; j = j->next) {
        ok = apply(j);
        now = j->now > now ? j->now : now;
        g_thumb_stale = g_thumb_stale || j->kind != JOB_LAST_PAGE;
    }
    if (ok && now)
        ok = storeSetNumber(g_store, "modified", now);
    if (ok && storeCommit(g_store)) {
        if (start)
            measureCommit(measureNowUs() - start);
        return STORE_OK;
    }
    StoreError error = storeLastError(g_store);
    storeRollback(g_store);
    return error;
}

// --- Thumbnails ---

static void thumbSize(const Page *page, Thumb *t)
{
    t->w = THUMB_W;
    t->h = (int)((int64_t)THUMB_W * page->h / page->w);
    if (t->h > THUMB_H) {
        t->h = THUMB_H;
        t->w = (int)((int64_t)THUMB_H * page->w / page->h);
    }
    t->w = t->w < 1 ? 1 : t->w;
    t->h = t->h < 1 ? 1 : t->h;
}

static uint16_t to565(uint32_t p)
{
    return (uint16_t)((p & 0xF8) << 8 | (p >> 8 & 0xFC) << 3 | (p >> 16 & 0xF8) >> 3);
}

static bool drawThumb(const Page *page, Thumb *t)
{
    thumbSize(page, t);
    size_t count = (size_t)t->w * t->h;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    uint8_t *mask = malloc(count);
    t->pixels = malloc(count * sizeof(*t->pixels));
    bool ok = pixels && mask && t->pixels;
    if (ok) {
        InkTarget target = {pixels, t->w, t->h, t->w, mask};
        inkCpuPage(&target, (InkView){0, 0, (float)t->w / (float)page->w}, page);
        for (size_t i = 0; i < count; i++)
            t->pixels[i] = to565(pixels[i]);
    }
    free(pixels);
    free(mask);
    return ok;
}

// The first page's, when the notebook is closed.
static void saveThumb(void)
{
    NotebookInfo info;
    if (!storeLoadInfo(g_store, &info))
        return;
    Page page;
    Thumb thumb = {0};
    if (storeLoadPage(g_store, info.pages[0].id, &page)) {
        if (drawThumb(&page, &thumb) && !storeSetThumb(g_store, &thumb))
            appLog("saver: the thumbnail couldn't be saved");
        pageFree(&page);
    }
    free(thumb.pixels);
    notebookInfoFree(&info);
}

// --- The open notebook ---

static void closeStore(void)
{
    if (!g_store)
        return;
    if (g_thumb_stale)
        saveThumb();
    storeClose(g_store);
    g_store = NULL;
    g_name[0] = 0;
}

static void giveOpened(StoreError error, const char *name)
{
    ResultNode *r = newResult(SAVER_OPENED, error, name);
    if (!r)
        return;
    if (error == STORE_OK && !storeLoadInfo(g_store, &r->result.info)) {
        r->result.error = storeLastError(g_store);
        closeStore();
    }
    r->result.has_backup = libraryHasBackup(g_folder, name);
    saverGive(r);
}

static void openNotebook(const Job *j)
{
    closeStore();
    char path[LIBRARY_PATH_MAX];
    StoreError error = STORE_MISSING;
    if (libraryPath(g_folder, j->name, path, sizeof(path)))
        g_store = storeOpen(path, true, &error);
    if (g_store) {
        snprintf(g_name, sizeof(g_name), "%s", j->name);
        g_thumb_stale = false;
        if (!libraryBackupIfDue(g_store, g_folder, g_name, j->now))
            appLog("saver: no backup of %s (error %d)", g_name, (int)storeLastError(g_store));
    }
    giveOpened(error, j->name);
}

static void createNotebook(const Job *j)
{
    closeStore();
    char name[LIBRARY_NAME_MAX] = "", path[LIBRARY_PATH_MAX];
    StoreError error = STORE_IO;
    libraryMakeFolders(g_folder);
    if (libraryNewName(g_folder, name) && libraryPath(g_folder, name, path, sizeof(path)))
        g_store = storeCreateSized(path, j->title, j->w, j->h, j->paper, j->now, &error);
    if (g_store) {
        snprintf(g_name, sizeof(g_name), "%s", name);
        g_thumb_stale = true;
    }
    giveOpened(error, name);
}

static void loadPage(const Job *j)
{
    ResultNode *r = newResult(SAVER_PAGE, STORE_MISSING, g_name);
    if (!r)
        return;
    if (g_store)
        r->result.error = storeLoadPage(g_store, j->page, &r->result.page) ? STORE_OK : storeLastError(g_store);
    r->result.page.id = j->page;
    saverGive(r);
}

// --- Pictures ---

// One page of the open notebook, as the picture of number (1 on): its file name into r.
static StoreError exportOne(const NotebookInfo *info, int index, const char *folder, bool guides, SaverResult *r)
{
    Page page;
    char path[LIBRARY_PATH_MAX + EXPORT_NAME_MAX];
    if (!storeLoadPage(g_store, info->pages[index].id, &page))
        return storeLastError(g_store);
    page.guides_hidden = !guides;
    bool ok = exportName(folder, info->title, g_name, index + 1, path, sizeof(path)) && exportPage(&page, path);
    char small[LIBRARY_PATH_MAX + EXPORT_NAME_MAX];  // Pixel art: at 1 pixel per cell too.
    ok = ok && (!pixelSide(&page) || (exportPixelName(folder, info->title, g_name, index + 1, small, sizeof(small)) &&
                                      exportPixels(&page, small)));
    pageFree(&page);
    if (!ok)
        return STORE_IO;
    if (r->count++ == 0)
        snprintf(r->file, sizeof(r->file), "%s", strrchr(path, '/') + 1);
    return STORE_OK;
}

static void exportPages(const Job *j)
{
    ResultNode *r = newResult(SAVER_EXPORTED, STORE_MISSING, g_name);
    if (!r)
        return;
    NotebookInfo info;
    char folder[LIBRARY_PATH_MAX];
    if (g_store && storeLoadInfo(g_store, &info)) {
        r->result.error = STORE_OK;
        if (!exportFolder(g_folder, folder, sizeof(folder)) || !(mkdir(folder, 0777) == 0 || errno == EEXIST))
            r->result.error = STORE_IO;
        for (int i = 0; i < info.page_count && r->result.error == STORE_OK; i++)
            if (!j->page || info.pages[i].id == j->page)
                r->result.error = exportOne(&info, i, folder, j->guides, &r->result);
        if (r->result.error == STORE_OK && r->result.count == 0)
            r->result.error = STORE_MISSING;  // No such page.
        notebookInfoFree(&info);
    }
    saverGive(r);
}

// The page (or every page: j->page 0) as one PDF; r's count says how many pages went in.
static StoreError pdfPages(const Job *j, const NotebookInfo *info, const char *folder, SaverResult *r)
{
    char path[LIBRARY_PATH_MAX + EXPORT_NAME_MAX];
    int number = 0;
    for (int i = 0; i < info->page_count && j->page; i++)
        number = info->pages[i].id == j->page ? i + 1 : number;
    if (j->page && !number)
        return STORE_MISSING;
    if (!exportPdfName(folder, info->title, g_name, number, path, sizeof(path)))
        return STORE_IO;
    PdfDoc *d = pdfBegin(path, info->title);
    StoreError error = d ? STORE_OK : STORE_IO;
    for (int i = 0; i < info->page_count && error == STORE_OK; i++) {
        Page page;
        if (j->page && info->pages[i].id != j->page)
            continue;
        if (!storeLoadPage(g_store, info->pages[i].id, &page)) {
            error = storeLastError(g_store);
            break;
        }
        page.guides_hidden = !j->guides;
        error = pdfAddPage(d, &page) ? STORE_OK : STORE_IO;
        pageFree(&page);
        r->count += error == STORE_OK;
    }
    if (error != STORE_OK)
        pdfAbort(d);
    else if (!pdfEnd(d))
        error = STORE_IO;
    r->count = error == STORE_OK ? r->count : 0;
    snprintf(r->file, sizeof(r->file), "%s", strrchr(path, '/') + 1);
    return error;
}

static void exportPdf(const Job *j)
{
    ResultNode *r = newResult(SAVER_EXPORTED, STORE_MISSING, g_name);
    if (!r)
        return;
    NotebookInfo info;
    char folder[LIBRARY_PATH_MAX];
    r->result.pdf = true;
    if (g_store && storeLoadInfo(g_store, &info)) {
        r->result.error = STORE_OK;
        if (!exportFolder(g_folder, folder, sizeof(folder)) || !(mkdir(folder, 0777) == 0 || errno == EEXIST))
            r->result.error = STORE_IO;
        else
            r->result.error = pdfPages(j, &info, folder, &r->result);
        notebookInfoFree(&info);
    }
    saverGive(r);
}

// --- The library ---

static void scan(const Job *j)
{
    ResultNode *r = newResult(SAVER_LIST, STORE_OK, "");
    if (!r)
        return;
    char folder[LIBRARY_PATH_MAX + 8];
    snprintf(folder, sizeof(folder), j->trash ? "%s/trash" : "%s", g_folder);
    closeStore();  // The open file can't be opened again; the app scans with no notebook open anyway.
    libraryRecover(g_folder);
    libraryScan(folder, &r->result.list);
    r->result.trash = j->trash;
    saverGive(r);
}

// A closed notebook, opened for a moment: renamed, or copied with a title.
static StoreError withNotebook(const Job *j)
{
    char path[LIBRARY_PATH_MAX], copy[LIBRARY_PATH_MAX], name[LIBRARY_NAME_MAX];
    StoreError error = STORE_MISSING;
    closeStore();
    Store *s = libraryPath(g_folder, j->name, path, sizeof(path)) ? storeOpen(path, false, &error) : NULL;
    if (!s)
        return error;
    bool ok;
    if (j->kind == JOB_RENAME)
        ok = storeBegin(s) && storeSetTitle(s, j->title) && storeCommit(s);
    else
        ok = libraryNewName(g_folder, name) && libraryPath(g_folder, name, copy, sizeof(copy)) &&
             storeCopyTo(s, copy, j->title, j->now);
    error = ok ? STORE_OK : storeLastError(s);
    if (!ok)
        storeRollback(s);
    storeClose(s);
    return ok ? STORE_OK : error == STORE_OK ? STORE_IO : error;
}

static StoreError changeLibrary(const Job *j)
{
    if (!strcmp(j->name, g_name))
        closeStore();
    switch (j->kind) {
    case JOB_TRASH:
        return libraryTrash(g_folder, j->name) ? STORE_OK : STORE_IO;
    case JOB_UNTRASH:
        return libraryUntrash(g_folder, j->name) ? STORE_OK : STORE_IO;
    case JOB_DELETE:
        return libraryDelete(g_folder, j->name) ? STORE_OK : STORE_IO;
    default:
        return withNotebook(j);
    }
}

void jobRun(const Job *j)
{
    switch (j->kind) {
    case JOB_OPEN:
        openNotebook(j);
        break;
    case JOB_CREATE:
        createNotebook(j);
        break;
    case JOB_LOAD_PAGE:
        loadPage(j);
        break;
    case JOB_CLOSE:
        closeStore();
        saverGiveSimple(SAVER_CLOSED, STORE_OK, "");
        break;
    case JOB_SCAN:
        scan(j);
        break;
    case JOB_EXPORT:
        exportPages(j);
        break;
    case JOB_EXPORT_PDF:
        exportPdf(j);
        break;
    case JOB_RESTORE:
        closeStore();
        saverGiveSimple(SAVER_RESTORED, libraryRestore(g_folder, j->name) ? STORE_OK : STORE_DAMAGED, j->name);
        break;
    default:
        saverGiveSimple(SAVER_CHANGED, changeLibrary(j), j->name);
        break;
    }
}

void jobsBegin(const char *folder)
{
    snprintf(g_folder, sizeof(g_folder), "%s", folder);
    g_store = NULL;
    g_name[0] = 0;
}

void jobsEnd(void)
{
    closeStore();
}

// --- Making jobs (the app's thread) ---

static Job *newJob(JobKind kind, int64_t page, int64_t op, int64_t now)
{
    Job *j = calloc(1, sizeof(*j));
    if (j) {
        j->kind = kind;
        j->page = page;
        j->op = op;
        j->now = now;
    }
    return j;
}

static void pushNamed(JobKind kind, const char *name, const char *title, int64_t now)
{
    Job *j = newJob(kind, 0, 0, now);
    if (j) {
        snprintf(j->name, sizeof(j->name), "%s", name ? name : "");
        snprintf(j->title, sizeof(j->title), "%s", title ? title : "");
    }
    saverPush(j);
}

void saverScan(bool trash)
{
    Job *j = newJob(JOB_SCAN, 0, 0, 0);
    if (j)
        j->trash = trash;
    saverPush(j);
}

void saverCreate(const char *title, PageSize size, Paper paper, int64_t now)
{
    int w, h;
    pageDimensions(size, &w, &h);
    saverCreateSized(title, w, h, paper, now);
}

void saverCreateSized(const char *title, int w, int h, Paper paper, int64_t now)
{
    Job *j = newJob(JOB_CREATE, 0, 0, now);
    if (j) {
        snprintf(j->title, sizeof(j->title), "%s", title);
        j->w = w;
        j->h = h;
        j->paper = paper;
    }
    saverPush(j);
}

void saverTrash(const char *name)
{
    pushNamed(JOB_TRASH, name, NULL, 0);
}

void saverUntrash(const char *name)
{
    pushNamed(JOB_UNTRASH, name, NULL, 0);
}

void saverDelete(const char *name)
{
    pushNamed(JOB_DELETE, name, NULL, 0);
}

void saverDuplicate(const char *name, const char *title, int64_t now)
{
    pushNamed(JOB_DUPLICATE, name, title, now);
}

void saverRename(const char *name, const char *title, int64_t now)
{
    pushNamed(JOB_RENAME, name, title, now);
}

void saverRestore(const char *name)
{
    pushNamed(JOB_RESTORE, name, NULL, 0);
}

void saverOpen(const char *name, int64_t now)
{
    pushNamed(JOB_OPEN, name, NULL, now);
}

void saverLoadPage(int64_t page)
{
    saverPush(newJob(JOB_LOAD_PAGE, page, 0, 0));
}

static bool g_export_guides = true;  // The main thread's, as the jobs are made there.

void saverSetExportGuides(bool shown)
{
    g_export_guides = shown;
}

static Job *exportJob(JobKind kind, int64_t page)
{
    Job *j = newJob(kind, page, 0, 0);
    if (j)
        j->guides = g_export_guides;
    return j;
}

void saverExport(int64_t page)
{
    saverPush(exportJob(JOB_EXPORT, page));
}

void saverExportPdf(int64_t page)
{
    saverPush(exportJob(JOB_EXPORT_PDF, page));
}

void saverClose(void)
{
    saverPush(newJob(JOB_CLOSE, 0, 0, 0));
}

bool saverAdd(int64_t page, const InkItem *item, int64_t op, int64_t now)
{
    Job *j = newJob(JOB_ADD, page, op, now);
    if (j && !inkItemCopy(&j->item, item)) {
        jobFree(j);
        return false;
    }
    return saverPush(j);
}

bool saverErase(int64_t page, const int64_t *ids, int count, int64_t op, int64_t now)
{
    Job *j = newJob(JOB_ERASE, page, op, now);
    int64_t *copy = j && count > 0 ? malloc((size_t)count * sizeof(*copy)) : NULL;
    if (!copy) {
        free(j);
        return false;
    }
    memcpy(copy, ids, (size_t)count * sizeof(*copy));
    j->ids = copy;
    j->count = count;
    return saverPush(j);
}

bool saverReplace(int64_t page, const int64_t *erase, int erase_count, const InkItem *add, int add_count,
                  int64_t op, int64_t now)
{
    Job *j = newJob(JOB_REPLACE, page, op, now);
    bool ok = j && erase_count >= 0 && add_count > 0;
    if (ok) {
        j->ids = malloc((size_t)(erase_count > 0 ? erase_count : 1) * sizeof(*j->ids));
        j->items = calloc((size_t)add_count, sizeof(*j->items));
        ok = j->ids && j->items;
    }
    if (ok) {
        memcpy(j->ids, erase, (size_t)erase_count * sizeof(*j->ids));
        j->count = erase_count;
        for (; ok && j->item_count < add_count; j->item_count++)
            ok = inkItemCopy(&j->items[j->item_count], &add[j->item_count]);
        j->item_count -= !ok;
    }
    if (!ok) {
        if (j)
            jobFree(j);
        return false;
    }
    return saverPush(j);
}

bool saverUndo(int64_t page, int64_t op, int64_t now)
{
    return saverPush(newJob(JOB_UNDO, page, op, now));
}

bool saverRedo(int64_t page, int64_t op, int64_t now)
{
    return saverPush(newJob(JOB_REDO, page, op, now));
}

bool saverAddPage(int64_t id, int position, int w, int h, Paper paper, int64_t now)
{
    Job *j = newJob(JOB_ADD_PAGE, id, 0, now);
    if (j) {
        j->position = position;
        j->w = w;
        j->h = h;
        j->paper = paper;
    }
    return saverPush(j);
}

bool saverDeletePage(int64_t id, int64_t now)
{
    return saverPush(newJob(JOB_DELETE_PAGE, id, 0, now));
}

bool saverSetPaper(int64_t page, Paper paper, int64_t now)
{
    Job *j = newJob(JOB_PAPER, page, 0, now);
    if (j)
        j->paper = paper;
    return saverPush(j);
}

bool saverSetLayers(int64_t page, const Layers *before, const Layers *after, int64_t op, int64_t now)
{
    Job *j = newJob(JOB_LAYERS, page, op, now);
    Layers *both = j ? malloc(2 * sizeof(*both)) : NULL;
    if (!both) {
        free(j);
        return false;
    }
    both[0] = *before;
    both[1] = *after;
    j->layers = both;
    return saverPush(j);
}

bool saverSetTitle(const char *title, int64_t now)
{
    Job *j = newJob(JOB_TITLE, 0, 0, now);
    if (j)
        snprintf(j->title, sizeof(j->title), "%s", title);
    return saverPush(j);
}

bool saverSetLastPage(int64_t page)
{
    return saverPush(newJob(JOB_LAST_PAGE, page, 0, 0));
}
