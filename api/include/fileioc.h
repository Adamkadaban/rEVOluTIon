#ifndef EVO_FILEIOC_H
#define EVO_FILEIOC_H

/* CE-compatible AppVar functions, on archive files. They follow the rules in
 * stdio.h: names have 1 to 8 letters or digits, and a file that is open for
 * writing is in RAM until ti_Close(), ti_SetArchiveStatus(true) or exit().
 *
 * Differences from the CE:
 * - Only AppVars exist. The functions for other variable types fail, and there
 *   are none for real numbers, lists, matrices, tokens or the VAT.
 * - Files can be larger than 64 KB, so sizes and offsets are size_t.
 * - ti_Close() returns 0 if the file could not be stored. Empty files are not stored.
 * - Garbage collection never runs during an app, so the functions given to
 *   ti_SetGCBehavior() are not called.
 * - ti_Detect() also finds Python programs and EVOKER apps. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OS_TYPE_APPVAR  0x15
#define OS_VAR_MAX_SIZE 0xFFFFF
#define EVO_FILE_NAME   9       /* longest name and its terminator */

typedef uint8_t ti_var_t;

/* Modes "r", "w", "a", "r+", "w+" and "a+". Returns a handle, 0 on error. */
uint8_t ti_Open(const char *name, const char *mode);
int ti_Close(uint8_t handle);
void ti_CloseAll(void);

size_t ti_Read(void *data, size_t size, size_t count, uint8_t handle);
size_t ti_Write(const void *data, size_t size, size_t count, uint8_t handle);
int ti_GetC(uint8_t handle);
int ti_PutC(char c, uint8_t handle);

int ti_Seek(int offset, unsigned origin, uint8_t handle);
int ti_Rewind(uint8_t handle);
size_t ti_Tell(uint8_t handle);
size_t ti_GetSize(uint8_t handle);
int ti_Resize(size_t size, uint8_t handle);

/* The data at the current offset. For a file opened with "r" it is in the
 * archive and cannot be written. Otherwise it is valid until the file grows. */
void *ti_GetDataPtr(uint8_t handle);
void ti_GetName(char *name, uint8_t handle);

int ti_IsArchived(uint8_t handle);
int ti_SetArchiveStatus(bool archive, uint8_t handle);
bool ti_ArchiveHasRoom(size_t bytes);
bool ti_ArchiveHasRoomVar(uint8_t handle);

/* Returns 0 on failure. */
int ti_Delete(const char *name);
/* Returns 0 on success, 1 if the new name is in use, 2 on other errors. */
uint8_t ti_Rename(const char *old_name, const char *new_name);

/* Find files that start with a text, or all files with NULL. Set *position to
 * NULL first. Returns 0 after the last one; the name is replaced on each call. */
char *ti_Detect(void **position, const char *text);

static inline uint8_t ti_OpenVar(const char *name, const char *mode, uint8_t type)
{
    return type == OS_TYPE_APPVAR ? ti_Open(name, mode) : 0;
}
static inline int ti_DeleteVar(const char *name, uint8_t type)
{
    return type == OS_TYPE_APPVAR && ti_Delete(name);
}
static inline uint8_t ti_RenameVar(const char *old_name, const char *new_name, uint8_t type)
{
    return type == OS_TYPE_APPVAR ? ti_Rename(old_name, new_name) : 2;
}
static inline char *ti_DetectVar(void **position, const char *text, uint8_t type)
{
    return type == OS_TYPE_APPVAR ? ti_Detect(position, text) : NULL;
}
static inline char *ti_DetectAny(void **position, const char *text, uint8_t *type)
{
    *type = OS_TYPE_APPVAR;
    return ti_Detect(position, text);
}
static inline void ti_SetGCBehavior(void (*before)(void), void (*after)(void))
{
    (void)before;
    (void)after;
}

#ifdef __cplusplus
}
#endif

#endif
