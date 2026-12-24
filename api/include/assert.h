/* No include guard: assert() is redefined from NDEBUG on every inclusion. */

#ifdef __cplusplus
extern "C" {
#endif

/* Prints the failure on the console, waits for a key, then aborts. */
void __evo_assert_fail(const char *expr, const char *file, unsigned line)
    __attribute__((noreturn));

#ifdef __cplusplus
}
#endif

#undef assert
#ifdef NDEBUG
#define assert(e) ((void)0)
#else
#define assert(e) ((e) ? (void)0 : __evo_assert_fail(#e, __FILE__, __LINE__))
#endif

#if !defined(__cplusplus) && !defined(static_assert) && \
    (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 202311L)
#define static_assert _Static_assert
#endif
