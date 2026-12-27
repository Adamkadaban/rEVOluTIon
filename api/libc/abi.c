/* Symbols that GCC and Clang reference implicitly on bare-metal Arm. */
#include <stdlib.h>
#include <string.h>
#include "internal.h"

#if defined(__arm__)

/* Run-time ABI memory helpers. Clang emits these for struct copies and clears.
 * Note that __aeabi_memset takes the length before the value. */
#define ALIAS(f) __attribute__((alias(#f)))

void __aeabi_memcpy(void *d, const void *s, size_t n);
void __aeabi_memmove(void *d, const void *s, size_t n);
void __aeabi_memset(void *d, size_t n, int c);
void __aeabi_memclr(void *d, size_t n);

void __aeabi_memcpy(void *d, const void *s, size_t n)  { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c)          { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n)                 { memset(d, 0, n); }

void __aeabi_memcpy4(void *, const void *, size_t)  ALIAS(__aeabi_memcpy);
void __aeabi_memcpy8(void *, const void *, size_t)  ALIAS(__aeabi_memcpy);
void __aeabi_memmove4(void *, const void *, size_t) ALIAS(__aeabi_memmove);
void __aeabi_memmove8(void *, const void *, size_t) ALIAS(__aeabi_memmove);
void __aeabi_memset4(void *, size_t, int)           ALIAS(__aeabi_memset);
void __aeabi_memset8(void *, size_t, int)           ALIAS(__aeabi_memset);
void __aeabi_memclr4(void *, size_t)                ALIAS(__aeabi_memclr);
void __aeabi_memclr8(void *, size_t)                ALIAS(__aeabi_memclr);

/* libgcc's division objects name these in unwind tables. Defining them keeps
 * its unwinder out of the image; nothing ever calls them. */
void __aeabi_unwind_cpp_pr0(void);
void __aeabi_unwind_cpp_pr1(void);
void __aeabi_unwind_cpp_pr2(void);
void __aeabi_unwind_cpp_pr0(void) { }
void __aeabi_unwind_cpp_pr1(void) { }
void __aeabi_unwind_cpp_pr2(void) { }

/* C++ support for code built with -fno-exceptions -fno-rtti
 * -fno-threadsafe-statics. */
int __cxa_atexit(void (*fn)(void *), void *arg, void *dso);
int __aeabi_atexit(void *arg, void (*fn)(void *), void *dso);
void __cxa_pure_virtual(void);

extern void *__dso_handle __attribute__((visibility("hidden")));
void *__dso_handle;

int __aeabi_atexit(void *arg, void (*fn)(void *), void *dso)
{
    return __cxa_atexit(fn, arg, dso);
}

void __cxa_pure_virtual(void) { abort(); }

/* operator new and delete under their mangled names. new aborts when memory
 * runs out, with a message, since it can neither throw nor return NULL. */
void *__evo_new(size_t n) __asm__("_Znwj");
void *__evo_new_array(size_t n) __asm__("_Znaj");
void __evo_delete(void *p) __asm__("_ZdlPv");
void __evo_delete_array(void *p) __asm__("_ZdaPv");
void __evo_delete_sized(void *p, size_t n) __asm__("_ZdlPvj");
void __evo_delete_array_sized(void *p, size_t n) __asm__("_ZdaPvj");
void *__evo_new_nothrow(size_t n) __asm__("_ZnwjRKSt9nothrow_t");
void *__evo_new_array_nothrow(size_t n) __asm__("_ZnajRKSt9nothrow_t");
void __evo_delete_nothrow(void *p) __asm__("_ZdlPvRKSt9nothrow_t");
void __evo_delete_array_nothrow(void *p) __asm__("_ZdaPvRKSt9nothrow_t");

void *__evo_new(size_t n)
{
    void *p = malloc(n);
    if (!p) __evo_fatal("Out of memory");
    return p;
}

void *__evo_new_array(size_t n)                    { return __evo_new(n); }
void __evo_delete(void *p)                         { free(p); }
void __evo_delete_array(void *p)                   { free(p); }
void __evo_delete_sized(void *p, size_t n)         { (void)n; free(p); }
void __evo_delete_array_sized(void *p, size_t n)   { (void)n; free(p); }

void *__evo_new_nothrow(size_t n)                  { return malloc(n); }
void *__evo_new_array_nothrow(size_t n)            { return malloc(n); }
void __evo_delete_nothrow(void *p)                 { free(p); }
void __evo_delete_array_nothrow(void *p)           { free(p); }

#endif
