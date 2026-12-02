// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fileio.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PATH_LIMIT 1024
#define COPY_CHUNK (64 * 1024)
#define RECOVER_MAX (1024 * 1024)

bool fileExists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

bool fileRemove(const char *path)
{
    return remove(path) == 0 || errno == ENOENT;
}

// Reads exactly size bytes: on the console a read past a file's end is an error, so the size is asked before.
static bool readAll(int fd, char *data, size_t size)
{
    size_t done = 0;
    while (done < size) {
        ssize_t n = read(fd, data + done, size - done);
        if (n <= 0)
            return false;
        done += (size_t)n;
    }
    return true;
}

static bool writeAll(int fd, const char *data, size_t size)
{
    size_t done = 0;
    while (done < size) {
        ssize_t n = write(fd, data + done, size - done);
        if (n <= 0)
            return false;
        done += (size_t)n;
    }
    return true;
}

char *fileRead(const char *path, size_t max, size_t *size)
{
    struct stat st;
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    char *data = NULL;
    if (fstat(fd, &st) == 0 && st.st_size >= 0 && (unsigned long long)st.st_size <= max)
        data = malloc((size_t)st.st_size + 1);
    if (data && !readAll(fd, data, (size_t)st.st_size)) {
        free(data);
        data = NULL;
    }
    close(fd);
    if (data) {
        data[st.st_size] = 0;
        *size = (size_t)st.st_size;
    }
    return data;
}

static bool partPath(const char *path, char out[PATH_LIMIT])
{
    int n = snprintf(out, PATH_LIMIT, "%s.part", path);
    return n > 0 && n < PATH_LIMIT;
}

static bool putInPlace(const char *part, const char *path)
{
    return fileRemove(path) && rename(part, path) == 0;
}

// Flushes and closes, and then puts the part in place; without ok, removes it.
static bool finish(int fd, bool ok, const char *part, const char *path)
{
    ok = ok && fsync(fd) == 0;
    ok = close(fd) == 0 && ok;
    if (!ok) {
        remove(part);
        return false;
    }
    return putInPlace(part, path);
}

struct FileOut {
    int fd;
    bool ok;
    size_t size;
    char path[PATH_LIMIT], part[PATH_LIMIT];
};

FileOut *fileOutBegin(const char *path)
{
    FileOut *f = calloc(1, sizeof(*f));
    if (!f)
        return NULL;
    int n = snprintf(f->path, sizeof(f->path), "%s", path);
    bool named = n > 0 && n < PATH_LIMIT && partPath(path, f->part);
    if (!named || (f->fd = open(f->part, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0) {
        free(f);
        return NULL;
    }
    f->ok = true;
    return f;
}

bool fileOutWrite(FileOut *f, const void *data, size_t size)
{
    f->ok = f->ok && writeAll(f->fd, data, size);
    f->size += f->ok ? size : 0;
    return f->ok;
}

size_t fileOutSize(const FileOut *f)
{
    return f->size;
}

bool fileOutEnd(FileOut *f)
{
    bool ok = finish(f->fd, f->ok, f->part, f->path);
    free(f);
    return ok;
}

void fileOutAbort(FileOut *f)
{
    if (!f)
        return;
    close(f->fd);
    remove(f->part);
    free(f);
}

bool fileReplace(const char *path, const void *data, size_t size)
{
    char part[PATH_LIMIT];
    int fd = partPath(path, part) ? open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    if (fd < 0)
        return false;
    return finish(fd, writeAll(fd, data, size), part, path);
}

bool fileRecover(const char *path, const char *marker)
{
    char part[PATH_LIMIT];
    if (!partPath(path, part))
        return false;
    if (fileExists(path)) {
        if (fileExists(part))
            remove(part);
        return true;
    }
    size_t size = 0, tail = strlen(marker);
    char *data = fileRead(part, RECOVER_MAX, &size);
    bool whole = data && size >= tail && !memcmp(data + size - tail, marker, tail);
    free(data);
    return whole && rename(part, path) == 0;
}

static bool copyBytes(int in, int out, long long size)
{
    char *chunk = malloc(COPY_CHUNK);
    bool ok = chunk != NULL;
    while (ok && size > 0) {
        size_t n = size < COPY_CHUNK ? (size_t)size : COPY_CHUNK;
        ok = readAll(in, chunk, n) && writeAll(out, chunk, n);
        size -= (long long)n;
    }
    free(chunk);
    return ok;
}

bool fileCopy(const char *from, const char *to)
{
    char part[PATH_LIMIT];
    struct stat st;
    int in = partPath(to, part) ? open(from, O_RDONLY) : -1;
    if (in < 0)
        return false;
    int out = fstat(in, &st) == 0 ? open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644) : -1;
    bool ok = out >= 0 && copyBytes(in, out, (long long)st.st_size);
    close(in);
    return out >= 0 && finish(out, ok, part, to);
}
