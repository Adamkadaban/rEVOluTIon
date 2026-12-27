/* Archive files as FILE streams and as fileioc handles. */
#include <errno.h>
#include <fileioc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"

#define SIZE_LIMIT 0xFFFFFu     /* of api->file_write */

enum {
    OPEN = 1, READ = 2, WRITE = 4, APPEND = 8, CONSOLE = 16,
    CHANGED = 32,               /* not stored yet */
    LENT = 64,                  /* the app has a pointer to the buffer and may change it */
    AT_END = 128, FAILED = 256
};

struct evo_file {
    const unsigned char *data;  /* in the archive, or the buffer of a writer */
    unsigned char *buffer;
    size_t size, capacity, pos;
    int unread;                 /* from ungetc(), or EOF */
    unsigned short flags;
    char name[EVO_FILE_NAME];
};

static FILE files[FOPEN_MAX];
static FILE console = { .flags = OPEN | WRITE | CONSOLE, .unread = EOF };
FILE *const stdout = &console;
FILE *const stderr = &console;

static int fail(int error)
{
    errno = error;
    return EOF;
}

/* Copy a name in upper case. Returns 0 if it is not a valid one. */
static int copy_name(char *out, const char *name)
{
    size_t n = 0;
    for (; name && name[n]; n++) {
        unsigned c = (unsigned char)name[n];
        if (n == EVO_FILE_NAME - 1) return 0;
        if (c - 'a' < 26u) c -= 'a' - 'A';
        if (c - 'A' >= 26u && (!n || c - '0' >= 10u)) return 0;
        out[n] = (char)c;
    }
    out[n] = 0;
    return n != 0;
}

static const void *find(const char *name, size_t *size)
{
    u32 length = 0;
    const void *data = evo_api()->file_find(name, &length);
    *size = length;
    return data;
}

/* Make room for `size` bytes, and some more if there is enough RAM. */
static int reserve(FILE *f, size_t size)
{
    if (size <= f->capacity) return 0;
    if (size > SIZE_LIMIT) return fail(ENOSPC);
    size_t more = size + size / 2 + 64;
    unsigned char *buffer = realloc(f->buffer, more);
    if (!buffer) buffer = realloc(f->buffer, more = size);
    if (!buffer) return fail(ENOMEM);
    f->data = f->buffer = buffer;
    f->capacity = more;
    return 0;
}

static int resize(FILE *f, size_t size)
{
    if (reserve(f, size)) return EOF;
    if (size > f->size) memset(f->buffer + f->size, 0, size - f->size);
    f->size = size;
    f->flags |= CHANGED;
    return 0;
}

static int store(FILE *f)
{
    AppAPI *api = evo_api();
    size_t old_size;
    if (!(f->flags & (CHANGED | LENT)) || f->flags & CONSOLE) return 0;
    const void *old = find(f->name, &old_size);
    if (!f->size) {
        if (old) api->file_delete(f->name);
    } else if (!old || old_size != f->size || memcmp(old, f->buffer, old_size)) {
        int error = api->file_write(f->name, f->buffer, f->size);
        if (error) {
            f->flags |= FAILED;
            return fail(error == -2 ? ENOSPC : EIO);
        }
    }
    f->flags &= (unsigned short)~CHANGED;
    return 0;
}

static void store_all(void)
{
    for (FILE *f = files; f != files + FOPEN_MAX; f++) store(f);
}

/* Open in `f`, or in any free place. */
static FILE *file_open_in(FILE *f, const char *name, const char *mode)
{
    unsigned flags;
    char key[EVO_FILE_NAME];

    switch (mode ? *mode : 0) {
    case 'r': flags = OPEN | READ; break;
    case 'w': flags = OPEN | WRITE; break;
    case 'a': flags = OPEN | WRITE | APPEND; break;
    default: fail(EINVAL); return NULL;
    }
    if (strchr(mode, '+')) flags |= READ | WRITE;
    if (!copy_name(key, name)) { fail(EINVAL); return NULL; }
    if (!f) for (f = files; f->flags;) if (++f == files + FOPEN_MAX) { fail(EMFILE); return NULL; }

    size_t size;
    const void *data = find(key, &size);
    if (*mode == 'r' && !data) { fail(ENOENT); return NULL; }
    if (data && strchr(mode, 'x')) { fail(EEXIST); return NULL; }
    memset(f, 0, sizeof *f);
    f->unread = EOF;
    memcpy(f->name, key, sizeof key);
    if (!(flags & WRITE)) {
        f->data = data;
        f->size = size;
    } else if (*mode == 'w') {
        flags |= CHANGED;
    } else if (data) {
        if (reserve(f, size)) return NULL;
        memcpy(f->buffer, data, size);
        f->size = size;
    }
    if (flags & WRITE) __evo_store_files = store_all;
    f->flags = (unsigned short)flags;
    return f;
}

static FILE *file_open(const char *name, const char *mode) { return file_open_in(NULL, name, mode); }

static int file_close(FILE *f)
{
    int result = store(f);
    if (f->flags & CONSOLE) return 0;
    free(f->buffer);
    f->buffer = NULL;
    f->flags = 0;
    return result;
}

static size_t file_read(FILE *f, void *out, size_t want)
{
    unsigned char *to = out;
    size_t done = 0;
    if (!(f->flags & READ)) {
        f->flags |= FAILED;
        fail(EBADF);
        return 0;
    }
    if (want && f->unread != EOF) {
        to[done++] = (unsigned char)f->unread;
        f->unread = EOF;
        f->pos++;
    }
    size_t left = f->pos < f->size ? f->size - f->pos : 0;
    if (want - done > left) {
        want = done + left;
        f->flags |= AT_END;
    }
    if (want > done) memcpy(to + done, f->data + f->pos, want - done);
    f->pos += want - done;
    return want;
}

static size_t file_write(FILE *f, const void *from, size_t count)
{
    if (f->flags & CONSOLE) {
        evo_console_write(from, count);
        return count;
    }
    if (!(f->flags & WRITE)) {
        fail(EBADF);
        goto failed;
    }
    if (!count) return 0;
    if (f->flags & APPEND) f->pos = f->size;
    if (count > SIZE_LIMIT || f->pos > SIZE_LIMIT - count) {
        fail(ENOSPC);
        goto failed;
    }
    size_t end = f->pos + count;
    if (end > f->size && resize(f, end)) goto failed;
    memmove(f->buffer + f->pos, from, count);
    f->pos = end;
    f->unread = EOF;
    f->flags |= CHANGED;
    return count;
failed:
    f->flags |= FAILED;
    return 0;
}

static int file_seek(FILE *f, long offset, int origin)
{
    long base = origin == SEEK_SET ? 0 : origin == SEEK_CUR ? (long)f->pos : (long)f->size;
    if (f->flags & CONSOLE || origin < SEEK_SET || origin > SEEK_END ||
        offset < -base || offset > (long)SIZE_LIMIT - base) return fail(EINVAL);
    f->pos = (size_t)(base + offset);
    f->unread = EOF;
    f->flags &= (unsigned short)~AT_END;
    return 0;
}

/* Whole elements that fit in `limit` bytes of address space, in bytes. */
static size_t total(size_t size, size_t count)
{
    size_t bytes;
    return __builtin_mul_overflow(size, count, &bytes) ? SIZE_MAX / size * size : bytes;
}

FILE *fopen(const char *__restrict name, const char *__restrict mode)
{
    return file_open(name, mode);
}

FILE *freopen(const char *__restrict name, const char *__restrict mode, FILE *__restrict f)
{
    if (f->flags & CONSOLE) { fail(EINVAL); return NULL; }
    file_close(f);
    return file_open_in(f, name, mode);
}

int fclose(FILE *f) { return file_close(f); }

int fflush(FILE *f)
{
    if (f) return store(f);
    int result = 0;
    for (f = files; f != files + FOPEN_MAX; f++) if (store(f)) result = EOF;
    return result;
}

size_t fread(void *__restrict buf, size_t size, size_t count, FILE *__restrict f)
{
    return size ? file_read(f, buf, total(size, count)) / size : 0;
}

size_t fwrite(const void *__restrict buf, size_t size, size_t count, FILE *__restrict f)
{
    return size ? file_write(f, buf, total(size, count)) / size : 0;
}

int fgetc(FILE *f)
{
    unsigned char c;
    return file_read(f, &c, 1) ? c : EOF;
}

int getc(FILE *f) { return fgetc(f); }

int ungetc(int c, FILE *f)
{
    if (c == EOF || !(f->flags & READ) || f->unread != EOF || !f->pos) return EOF;
    f->unread = (unsigned char)c;
    f->pos--;
    f->flags &= (unsigned short)~AT_END;
    return f->unread;
}

char *fgets(char *__restrict buf, int size, FILE *__restrict f)
{
    int n = 0, c;
    if (size <= 0) return NULL;
    while (n < size - 1 && (c = fgetc(f)) != EOF) {
        buf[n++] = (char)c;
        if (c == '\n') break;
    }
    if (!n && size > 1) return NULL;
    buf[n] = 0;
    return buf;
}

int fputc(int c, FILE *f)
{
    unsigned char byte = (unsigned char)c;
    return file_write(f, &byte, 1) ? byte : EOF;
}

int putc(int c, FILE *f) { return fputc(c, f); }

int fputs(const char *__restrict s, FILE *__restrict f)
{
    size_t length = strlen(s);
    return file_write(f, s, length) == length ? 0 : EOF;
}

int fseek(FILE *f, long offset, int origin) { return file_seek(f, offset, origin); }
long ftell(FILE *f) { return f->flags & CONSOLE ? fail(EINVAL) : (long)f->pos; }

int fgetpos(FILE *__restrict f, fpos_t *__restrict position)
{
    *position = ftell(f);
    return *position < 0 ? EOF : 0;
}
int fsetpos(FILE *f, const fpos_t *position) { return fseek(f, *position, SEEK_SET); }

void rewind(FILE *f)
{
    file_seek(f, 0, SEEK_SET);
    clearerr(f);
}

int feof(FILE *f)   { return (f->flags & AT_END) != 0; }
int ferror(FILE *f) { return (f->flags & FAILED) != 0; }
void clearerr(FILE *f) { f->flags &= (unsigned short)~(AT_END | FAILED); }

int remove(const char *name)
{
    char key[EVO_FILE_NAME];
    if (!copy_name(key, name)) return fail(EINVAL);
    return evo_api()->file_delete(key) ? fail(ENOENT) : 0;
}

int rename(const char *from, const char *to)
{
    char old[EVO_FILE_NAME], new[EVO_FILE_NAME];
    size_t size;
    if (!copy_name(old, from) || !copy_name(new, to)) return fail(EINVAL);
    const void *data = find(old, &size);
    if (data && !strcmp(old, new)) return 0;
    /* A file that is open for writing is stored under its new name later. */
    for (FILE *f = files; f != files + FOPEN_MAX; f++) {
        if (!(f->flags & WRITE) || strcmp(f->name, old)) continue;
        memcpy(f->name, new, sizeof new);
        f->flags |= CHANGED;
        if (data) evo_api()->file_delete(old);
        return 0;
    }
    if (!data) return fail(ENOENT);
    /* Do not make the OS read the flash that it is writing. */
    void *copy = malloc(size);
    if (!copy) return fail(ENOMEM);
    int error = evo_api()->file_write(new, memcpy(copy, data, size), size);
    free(copy);
    if (error) return fail(error == -2 ? ENOSPC : EIO);
    evo_api()->file_delete(old);
    return 0;
}

/* fileioc: handle n is files[n - 1]. */
static FILE *handle_file(uint8_t handle)
{
    FILE *f = files + handle - 1;
    if (handle && handle <= FOPEN_MAX && f->flags) return f;
    fail(EBADF);
    return NULL;
}

uint8_t ti_Open(const char *name, const char *mode)
{
    FILE *f = file_open(name, mode);
    if (!f) return 0;
    /* CE variables can always be read, whatever the mode. */
    f->flags |= READ;
    return (uint8_t)(f - files + 1);
}

int ti_Close(uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f && !file_close(f);
}

void ti_CloseAll(void)
{
    for (FILE *f = files; f != files + FOPEN_MAX; f++) if (f->flags) file_close(f);
}

size_t ti_Read(void *data, size_t size, size_t count, uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f ? fread(data, size, count, f) : 0;
}

size_t ti_Write(const void *data, size_t size, size_t count, uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f ? fwrite(data, size, count, f) : 0;
}

int ti_GetC(uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f ? fgetc(f) : EOF;
}

int ti_PutC(char c, uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f ? fputc(c, f) : EOF;
}

int ti_Seek(int offset, unsigned origin, uint8_t handle)
{
    FILE *f = handle_file(handle);
    if (!f) return EOF;
    size_t before = f->pos;
    if (file_seek(f, offset, (int)origin)) return EOF;
    if (f->pos <= f->size) return 0;
    f->pos = before;
    return fail(EINVAL);
}

int ti_Rewind(uint8_t handle) { return ti_Seek(0, SEEK_SET, handle); }

size_t ti_Tell(uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f ? f->pos : 0;
}

size_t ti_GetSize(uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f ? f->size : 0;
}

int ti_Resize(size_t size, uint8_t handle)
{
    FILE *f = handle_file(handle);
    if (!f) return -1;
    if (!(f->flags & WRITE) || resize(f, size)) return 0;
    if (f->pos > size) f->pos = size;
    return (int)size;
}

void *ti_GetDataPtr(uint8_t handle)
{
    FILE *f = handle_file(handle);
    if (!f) return NULL;
    if (f->flags & WRITE) f->flags |= LENT;
    return (void *)(uintptr_t)(f->data + f->pos);
}

int ti_IsArchived(uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f && !(f->flags & WRITE);
}

int ti_SetArchiveStatus(bool archive, uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f && (!archive || !store(f));
}

void ti_GetName(char *name, uint8_t handle)
{
    FILE *f = handle_file(handle);
    strcpy(name, f ? f->name : "");
}

int ti_Delete(const char *name) { return !remove(name); }

uint8_t ti_Rename(const char *old_name, const char *new_name)
{
    size_t size;
    char key[EVO_FILE_NAME];
    if (!copy_name(key, new_name)) return 2;
    if (find(key, &size)) return 1;
    return rename(old_name, new_name) ? 2 : 0;
}

bool ti_ArchiveHasRoom(size_t bytes) { return evo_api()->file_space() >= bytes; }

bool ti_ArchiveHasRoomVar(uint8_t handle)
{
    FILE *f = handle_file(handle);
    return f && ti_ArchiveHasRoom(f->size);
}

char *ti_Detect(void **position, const char *text)
{
    static char name[EVO_FILE_NAME];
    u32 cursor = (u32)(uintptr_t)*position, size;
    size_t length = text ? strlen(text) : 0;
    const void *data;
    while ((data = evo_api()->file_next(&cursor, name, &size)) != NULL)
        if (size >= length && (!length || !memcmp(data, text, length))) break;
    *position = (void *)(uintptr_t)cursor;
    return data ? name : NULL;
}
