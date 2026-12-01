// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cutdisk.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define FDS 1024
#define PATHS 256
#define PATH_LEN 512
#define UNDER "/tmp/kaicanvas_"

typedef enum { D_CREATE, D_WRITE, D_TRUNCATE, D_SYNC, D_REMOVE, D_RENAME } DiskOpKind;

typedef struct {
    DiskOpKind kind;
    char path[PATH_LEN], to[PATH_LEN];
    long offset;
    size_t size;
    unsigned char *data;
} DiskOp;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_open_paths[FDS][PATH_LEN];
static bool g_open_writes[FDS];
static char g_folder[PATH_LEN];
static bool g_recording, g_fail_sync;
static DiskOp *g_ops;
static int g_count, g_capacity, g_double_opens;
static long g_full_after = -1;

int __real_open(const char *path, int flags, ...);
ssize_t __real_write(int fd, const void *data, size_t size);
int __real_close(int fd);
int __real_fsync(int fd);
int __real_ftruncate(int fd, off_t size);
int __real_remove(const char *path);
int __real_rename(const char *from, const char *to);
FILE *__real_fopen(const char *path, const char *mode);
int __real_fclose(FILE *f);

// --- Recording ---

static bool recorded(const char *path)
{
    return g_recording && !strncmp(path, g_folder, strlen(g_folder));
}

static DiskOp *add(DiskOpKind kind, const char *path)
{
    if (g_count == g_capacity) {
        g_capacity = g_capacity ? g_capacity * 2 : 1024;
        g_ops = realloc(g_ops, (size_t)g_capacity * sizeof(*g_ops));
    }
    DiskOp *op = &g_ops[g_count++];
    memset(op, 0, sizeof(*op));
    op->kind = kind;
    snprintf(op->path, sizeof(op->path), "%s", path + strlen(g_folder));
    return op;
}

void cutRecord(const char *folder)
{
    cutForget();
    snprintf(g_folder, sizeof(g_folder), "%s", folder);
    g_recording = true;
}

void cutStop(void)
{
    g_recording = false;
}

void cutForget(void)
{
    for (int i = 0; i < g_count; i++)
        free(g_ops[i].data);
    free(g_ops);
    g_ops = NULL;
    g_count = g_capacity = 0;
    g_recording = false;
}

int cutCount(void)
{
    pthread_mutex_lock(&g_lock);
    int n = g_count;
    pthread_mutex_unlock(&g_lock);
    return n;
}

void cutFullAfter(long bytes)
{
    pthread_mutex_lock(&g_lock);
    g_full_after = bytes;
    pthread_mutex_unlock(&g_lock);
}

void cutFailSync(bool fail)
{
    pthread_mutex_lock(&g_lock);
    g_fail_sync = fail;
    pthread_mutex_unlock(&g_lock);
}

int cutDoubleOpens(void)
{
    return g_double_opens;
}

// --- The wrapped calls ---

static bool openForWriting(const char *path)
{
    for (int i = 0; i < FDS; i++)
        if (g_open_writes[i] && !strcmp(g_open_paths[i], path))
            return true;
    return false;
}

static bool refused(const char *path)
{
    if (strncmp(path, UNDER, strlen(UNDER)) || !openForWriting(path))
        return false;
    g_double_opens++;
    fprintf(stderr, "cutdisk: %s is already open for writing\n", path);
    errno = EBUSY;
    return true;
}

static void remember(int fd, const char *path, bool writes)
{
    if (fd < 0 || fd >= FDS)
        return;
    snprintf(g_open_paths[fd], PATH_LEN, "%s", path);
    g_open_writes[fd] = writes;
}

int __wrap_open(const char *path, int flags, ...)
{
    va_list args;
    va_start(args, flags);
    int mode = flags & O_CREAT ? va_arg(args, int) : 0;
    va_end(args);
    pthread_mutex_lock(&g_lock);
    int fd = -1;
    if (!refused(path)) {
        struct stat st;
        bool existed = stat(path, &st) == 0;
        fd = __real_open(path, flags, mode);
        remember(fd, path, (flags & O_ACCMODE) != O_RDONLY);
        if (fd >= 0 && recorded(path)) {
            if (!existed)
                add(D_CREATE, path);
            else if (flags & O_TRUNC)
                add(D_TRUNCATE, path);
        }
    }
    pthread_mutex_unlock(&g_lock);
    return fd;
}

// How much of size the card has room for.
static size_t roomFor(size_t size)
{
    if (g_full_after < 0)
        return size;
    size_t n = (size_t)g_full_after < size ? (size_t)g_full_after : size;
    g_full_after -= (long)n;
    return n;
}

ssize_t __wrap_write(int fd, const void *data, size_t size)
{
    if (fd < 3 || fd >= FDS || !g_open_paths[fd][0])
        return __real_write(fd, data, size);
    pthread_mutex_lock(&g_lock);
    size_t n = roomFor(size);
    ssize_t done = -1;
    if (n == 0 && size > 0) {
        errno = ENOSPC;
    } else {
        long at = (long)lseek(fd, 0, SEEK_CUR);
        done = __real_write(fd, data, n);
        if (done > 0 && recorded(g_open_paths[fd])) {
            DiskOp *op = add(D_WRITE, g_open_paths[fd]);
            op->offset = at;
            op->size = (size_t)done;
            op->data = malloc((size_t)done);
            memcpy(op->data, data, (size_t)done);
        }
    }
    pthread_mutex_unlock(&g_lock);
    return done;
}

int __wrap_close(int fd)
{
    pthread_mutex_lock(&g_lock);
    if (fd >= 0 && fd < FDS) {
        g_open_paths[fd][0] = 0;
        g_open_writes[fd] = false;
    }
    int rc = __real_close(fd);
    pthread_mutex_unlock(&g_lock);
    return rc;
}

int __wrap_fsync(int fd)
{
    pthread_mutex_lock(&g_lock);
    int rc = 0;
    if (g_fail_sync) {
        errno = EIO;
        rc = -1;
    } else if (fd >= 0 && fd < FDS && recorded(g_open_paths[fd])) {
        add(D_SYNC, g_open_paths[fd]);  // The tests' own flushes are only recorded: the PC's disk isn't what's tested.
    }
    pthread_mutex_unlock(&g_lock);
    return rc;
}

int __wrap_ftruncate(int fd, off_t size)
{
    pthread_mutex_lock(&g_lock);
    int rc = __real_ftruncate(fd, size);
    if (rc == 0 && fd >= 0 && fd < FDS && recorded(g_open_paths[fd]))
        add(D_TRUNCATE, g_open_paths[fd])->size = (size_t)size;
    pthread_mutex_unlock(&g_lock);
    return rc;
}

int __wrap_remove(const char *path)
{
    pthread_mutex_lock(&g_lock);
    int rc = __real_remove(path), error = errno;
    if (rc == 0 && recorded(path))
        add(D_REMOVE, path);
    pthread_mutex_unlock(&g_lock);
    errno = error;
    return rc;
}

int __wrap_rename(const char *from, const char *to)
{
    struct stat st;
    if (!strncmp(to, UNDER, strlen(UNDER)) && stat(to, &st) == 0) {  // As the console's card.
        errno = EEXIST;
        return -1;
    }
    pthread_mutex_lock(&g_lock);
    int rc = __real_rename(from, to);
    if (rc == 0 && recorded(from)) {
        DiskOp *op = add(D_RENAME, from);
        snprintf(op->to, sizeof(op->to), "%s", to + strlen(g_folder));
    }
    pthread_mutex_unlock(&g_lock);
    return rc;
}

FILE *__wrap_fopen(const char *path, const char *mode)
{
    pthread_mutex_lock(&g_lock);
    FILE *f = refused(path) ? NULL : __real_fopen(path, mode);
    if (f)
        remember(fileno(f), path, mode[0] != 'r' || strchr(mode, '+'));
    pthread_mutex_unlock(&g_lock);
    return f;
}

int __wrap_fclose(FILE *f)
{
    pthread_mutex_lock(&g_lock);
    int fd = fileno(f);
    if (fd >= 0 && fd < FDS) {
        g_open_paths[fd][0] = 0;
        g_open_writes[fd] = false;
    }
    int rc = __real_fclose(f);
    pthread_mutex_unlock(&g_lock);
    return rc;
}

// --- The card after a cut ---

typedef struct {
    char path[PATH_LEN];
    bool exists, synced;
    unsigned char *data;
    size_t size, capacity;
} DiskFile;

static DiskFile g_files[PATHS];
static int g_file_count;

static DiskFile *fileAt(const char *path)
{
    for (int i = 0; i < g_file_count; i++)
        if (!strcmp(g_files[i].path, path))
            return &g_files[i];
    if (g_file_count == PATHS) {
        fprintf(stderr, "cutdisk: too many files\n");
        abort();
    }
    DiskFile *f = &g_files[g_file_count++];
    memset(f, 0, sizeof(*f));
    snprintf(f->path, sizeof(f->path), "%s", path);
    return f;
}

static void resize(DiskFile *f, size_t size)
{
    if (size > f->capacity) {
        f->capacity = size * 2;
        f->data = realloc(f->data, f->capacity);
    }
    if (size > f->size)
        memset(f->data + f->size, 0, size - f->size);
    f->size = size;
}

// The last operation before `count` that flushed the file that operation i is of, following its renames. -1: none.
static bool flushedLater(int i, int count)
{
    char path[PATH_LEN];
    snprintf(path, sizeof(path), "%s", g_ops[i].path);
    for (int k = i + 1; k < count; k++) {
        const DiskOp *op = &g_ops[k];
        if (strcmp(op->path, path))
            continue;
        if (op->kind == D_SYNC)
            return true;
        if (op->kind == D_REMOVE)
            return false;
        if (op->kind == D_RENAME)
            snprintf(path, sizeof(path), "%s", op->to);
    }
    return false;
}

static unsigned g_seed;

static unsigned nextRandom(void)
{
    g_seed = g_seed * 1103515245u + 12345u;
    return g_seed >> 16 & 0x7FFF;
}

// A write that may have reached the card in part, by sectors.
static void writeTorn(DiskFile *f, const DiskOp *op, size_t sector)
{
    for (size_t at = 0; at < op->size;) {
        size_t n = sector - ((size_t)op->offset + at) % sector;
        n = n > op->size - at ? op->size - at : n;
        if (nextRandom() % 2) {
            size_t end = (size_t)op->offset + at + n;
            if (end > f->size)
                resize(f, end);
            memcpy(f->data + op->offset + at, op->data + at, n);
        }
        at += n;
    }
}

static void applyData(const DiskOp *op, bool safe, CutVariant variant)
{
    DiskFile *f = fileAt(op->path);
    if (!safe && (variant == CUT_SYNCED || variant == CUT_NAMES_LOST))
        return;
    bool torn = !safe && (variant == CUT_RANDOM || variant == CUT_NEW_LOST);
    if (op->kind == D_TRUNCATE) {
        if (!torn || nextRandom() % 2)
            resize(f, op->size);
    } else if (torn) {
        writeTorn(f, op, variant == CUT_RANDOM ? 512 : 4096);
    } else {
        if ((size_t)op->offset + op->size > f->size)
            resize(f, (size_t)op->offset + op->size);
        memcpy(f->data + op->offset, op->data, op->size);
    }
}

static void applyName(const DiskOp *op)
{
    DiskFile *f = fileAt(op->path);
    if (op->kind == D_CREATE) {
        f->exists = true;
        f->synced = false;
        f->size = 0;
    } else if (op->kind == D_SYNC) {
        f->synced = true;
    } else if (op->kind == D_REMOVE) {
        f->exists = false;
        f->size = 0;
    } else {
        DiskFile *to = fileAt(op->to);
        unsigned char *data = to->data;
        size_t capacity = to->capacity;
        f = fileAt(op->path);
        to->exists = true, to->synced = f->synced;
        to->data = f->data, to->size = f->size, to->capacity = f->capacity;
        f->exists = false;
        f->data = data, f->size = 0, f->capacity = capacity;
    }
}

static void writeOut(const char *folder, bool drop_new)
{
    for (int i = 0; i < g_file_count; i++) {
        DiskFile *f = &g_files[i];
        if (!f->exists || (drop_new && !f->synced))
            continue;
        char path[2 * PATH_LEN];
        snprintf(path, sizeof(path), "%s%s", folder, f->path);
        for (char *p = path + strlen(folder) + 1; (p = strchr(p, '/')) != NULL; p++) {
            *p = 0;
            mkdir(path, 0777);
            *p = '/';
        }
        FILE *out = __real_fopen(path, "wb");
        if (out) {
            if (f->size > 0)
                fwrite(f->data, 1, f->size, out);
            __real_fclose(out);
        }
    }
}

void cutReplay(int count, CutVariant variant, unsigned seed, const char *folder)
{
    g_seed = seed * 2654435761u + 1;
    int last_sync = -1;
    for (int i = 0; i < count; i++)
        if (g_ops[i].kind == D_SYNC)
            last_sync = i;
    for (int i = 0; i < count; i++) {
        const DiskOp *op = &g_ops[i];
        bool names = op->kind == D_REMOVE || op->kind == D_RENAME;
        if (names && variant == CUT_NAMES_LOST && i > last_sync)
            break;  // What came after it goes to files that the card doesn't know by that name.
        if (op->kind == D_WRITE || op->kind == D_TRUNCATE)
            applyData(op, variant == CUT_ALL || flushedLater(i, count), variant);
        else
            applyName(op);
    }
    cutClean(folder);
    writeOut(folder, variant == CUT_NEW_LOST);
    for (int i = 0; i < g_file_count; i++)
        free(g_files[i].data);
    g_file_count = 0;
}

void cutClean(const char *folder)
{
    mkdir(folder, 0777);
    DIR *d = opendir(folder);
    for (struct dirent *e; d && (e = readdir(d)) != NULL;) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        char path[2 * PATH_LEN];
        snprintf(path, sizeof(path), "%s/%s", folder, e->d_name);
        struct stat st;
        if (stat(path, &st) == 0 && S_ISDIR(st.st_mode))
            cutClean(path);
        __real_remove(path);
    }
    if (d)
        closedir(d);
}
