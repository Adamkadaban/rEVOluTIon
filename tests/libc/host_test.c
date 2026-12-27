/* Host tests for api/libc. Compiled against the Evo headers; every libc symbol
 * is then prefixed with objcopy so that it cannot collide with the host's. */
#include <alloca.h>
#include <byteswap.h>
#include <ctype.h>
#include <errno.h>
#include <fontlibc.h>
#include <tice.h>
#include <fileioc.h>
#include <inttypes.h>
#include <limits.h>
#include <stdbit.h>
#include <stdckdint.h>
#include <compression.h>
#include <graphx.h>
#include <keypadc.h>
#include "evo_keys.h"
#include "evo_lib.h"
#include <math.h>
#include <time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../api/libc/internal.h"

void host_fail(const char *file, int line, const char *expr);
void host_log(const char *s);
void host_abort(void);
int host_aborts(void (*fn)(void *), void *arg);
long host_strtol(const char *s, int base, int *used, int *range);
unsigned long host_strtoul(const char *s, int base, int *used, int *range);
int host_snprintf(char *buf, size_t n, const char *fmt, ...);

#define CHECK(e) do { if (!(e)) host_fail(__FILE__, __LINE__, #e); } while (0)
#define SIGN(x) (((x) > 0) - ((x) < 0))

/* Pieces of the runtime that crt0.S and runtime.c supply on the target. */
struct evo_crt_state __evo_crt_state;
void (*__evo_store_files)(void);
void (*__evo_show_screen)(void);
AppAPI *evo_api(void) { return __evo_crt_state.api; }
void abort(void) { host_abort(); for (;;) { } }

static void test_mem(void)
{
    static unsigned char a[80], b[80], src[80];
    for (unsigned i = 0; i < sizeof src; i++) src[i] = (unsigned char)(i * 7 + 1);

    for (size_t d = 0; d < 9; d++)
        for (size_t s = 0; s < 9; s++)
            for (size_t n = 0; n < 40; n++) {
                for (size_t i = 0; i < sizeof a; i++) a[i] = b[i] = 0xEE;
                for (size_t i = 0; i < n; i++) b[d + i] = src[s + i];
                CHECK(memcpy(a + d, src + s, n) == a + d);
                for (size_t i = 0; i < sizeof a; i++) CHECK(a[i] == b[i]);

                /* memmove within one buffer, in both directions */
                for (size_t i = 0; i < sizeof a; i++) a[i] = b[i] = src[i];
                for (size_t i = 0; i < n; i++) b[d + i] = src[s + i];
                CHECK(memmove(a + d, a + s, n) == a + d);
                for (size_t i = 0; i < sizeof a; i++) CHECK(a[i] == b[i]);

                for (size_t i = 0; i < sizeof a; i++) a[i] = 0xEE;
                CHECK(memset(a + d, 0x1A5, n) == a + d);
                for (size_t i = 0; i < sizeof a; i++)
                    CHECK(a[i] == (i >= d && i < d + n ? 0xA5 : 0xEE));
            }
    CHECK(memcmp("a\xff", "a\x01", 2) > 0);
    CHECK(memcmp("abc", "abd", 2) == 0);
    CHECK(memcmp("x", "y", 0) == 0);
    CHECK(memchr("abc", 'c', 2) == NULL);
    CHECK(*(char *)memchr("ab\xff", 0xff, 3) == '\xff');
}

static void test_str(void)
{
    char buf[16], *save, *t;
    const char *h = "abcabd";

    CHECK(strlen("") == 0 && strlen("abc") == 3 && strnlen("abcdef", 4) == 4);
    CHECK(!strcmp(strcpy(buf, "hey"), "hey"));
    memset(buf, 'x', sizeof buf);
    strncpy(buf, "ab", 5);
    CHECK(!memcmp(buf, "ab\0\0\0x", 6));
    strncpy(buf, "abcdef", 3);
    CHECK(buf[2] == 'c' && buf[3] == 0);
    strcpy(buf, "ab");
    CHECK(!strcmp(strcat(buf, "cd"), "abcd"));
    CHECK(!strcmp(strncat(buf, "efgh", 2), "abcdef"));
    CHECK(strlcpy(buf, "abcdef", 4) == 6 && !strcmp(buf, "abc"));
    CHECK(strlcat(buf, "defgh", 6) == 8 && !strcmp(buf, "abcde"));
    CHECK(strlcat(buf, "zz", 3) == 5 && !strcmp(buf, "abcde"));
    CHECK(strlcpy(buf, "q", 0) == 1 && !strcmp(buf, "abcde"));

    CHECK(strcmp("a", "b") < 0 && strcmp("b", "a") > 0 && strcmp("a", "ab") < 0);
    CHECK(strcmp("\xff", "a") > 0);
    CHECK(strncmp("abc", "abd", 2) == 0 && strncmp("abc", "abd", 3) < 0);
    CHECK(strncmp("ab", "ab", 9) == 0);
    CHECK(strchr(h, 'b') == h + 1 && strrchr(h, 'b') == h + 4);
    CHECK(strchr(h, 0) == h + 6 && strrchr(h, 0) == h + 6);
    CHECK(!strchr(h, 'z') && !strrchr(h, 'z'));
    CHECK(strstr(h, "abd") == h + 3 && strstr(h, "") == h && !strstr(h, "abe"));
    CHECK(!strstr("ab", "abc"));
    CHECK(strspn("aabbc", "ab") == 4 && strcspn("aabbc", "cb") == 2);
    CHECK(strcspn("abc", "") == 3 && strspn("abc", "") == 0);
    CHECK(strpbrk(h, "dc") == h + 2 && !strpbrk(h, "xyz"));

    strcpy(buf, ",a,,b;c,");
    t = strtok_r(buf, ",;", &save);  CHECK(!strcmp(t, "a"));
    t = strtok_r(NULL, ",;", &save); CHECK(!strcmp(t, "b"));
    t = strtok_r(NULL, ",;", &save); CHECK(!strcmp(t, "c"));
    CHECK(!strtok_r(NULL, ",;", &save) && !strtok_r(NULL, ",;", &save));
    strcpy(buf, "only");
    CHECK(!strcmp(strtok(buf, " "), "only") && !strtok(NULL, " "));
    CHECK(!strcmp(strerror(ENOMEM), "Out of memory"));
    CHECK(!strcmp(strerror(-3), "Unknown error"));
}

static void test_ctype(void)
{
    for (int c = -1; c < 256; c++) {
        int lo = c >= 'a' && c <= 'z', up = c >= 'A' && c <= 'Z';
        int dg = c >= '0' && c <= '9';
        CHECK(!!islower(c) == lo && !!isupper(c) == up && !!isdigit(c) == dg);
        CHECK(!!isalpha(c) == (lo || up) && !!isalnum(c) == (lo || up || dg));
        CHECK(!!isspace(c) == (c == ' ' || (c >= 9 && c <= 13)));
        CHECK(!!isprint(c) == (c >= 32 && c < 127));
        CHECK(!!isgraph(c) == (c > 32 && c < 127));
        CHECK(!!iscntrl(c) == ((c >= 0 && c < 32) || c == 127));
        CHECK(!!ispunct(c) == (c > 32 && c < 127 && !(lo || up || dg)));
        CHECK(!!isxdigit(c) == (dg || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')));
        CHECK(!!isblank(c) == (c == ' ' || c == '\t'));
        CHECK(tolower(c) == (up ? c + 32 : c) && toupper(c) == (lo ? c - 32 : c));
    }
}

static void test_convert(void)
{
    static const char *const in[] = {
        "", " ", "0", "-0", "+7", "  \t\n42xyz", "-42", "--1", "+-1", "0x", "0xg",
        "0x1F", "-0X1f", "x1", "077", "08", "09", "z", "Zz", "101", "102",
        "2147483647", "2147483648", "-2147483648", "-2147483649", "4294967295",
        "4294967296", "-4294967295", "-4294967296", "9223372036854775807",
        "9223372036854775808", "-9223372036854775808", "-9223372036854775809",
        "18446744073709551615", "18446744073709551616", "-18446744073709551615",
        "99999999999999999999999z", "0xffffffffffffffffffff", "-", "+", " -x",
    };
    static const int bases[] = { 0, 2, 3, 8, 10, 16, 36 };

    for (size_t i = 0; i < sizeof in / sizeof *in; i++)
        for (size_t j = 0; j < sizeof bases / sizeof *bases; j++) {
            int used, range;
            char *end;
            long want = host_strtol(in[i], bases[j], &used, &range), got;
            unsigned long uwant, ugot;
            errno = 0;
            got = strtol(in[i], &end, bases[j]);
            CHECK(got == want && end - in[i] == used && (errno == ERANGE) == range);
            uwant = host_strtoul(in[i], bases[j], &used, &range);
            errno = 0;
            ugot = strtoul(in[i], &end, bases[j]);
            CHECK(ugot == uwant && end - in[i] == used && (errno == ERANGE) == range);
        }
    for (int base = -1; base < 40; base += 38) {
        errno = 0;
        CHECK(strtol("1", NULL, base) == 0 && errno == EINVAL);
    }
    CHECK(atoi(" -12a") == -12 && atol("99") == 99);
    CHECK(abs(-3) == 3 && labs(-4L) == 4 && llabs(-5LL) == 5);
    CHECK(div(-7, 2).quot == -3 && div(-7, 2).rem == -1 && ldiv(9, 4).rem == 1);
    srand(5);
    { int a = rand(), b = rand(); srand(5); CHECK(a == rand() && b == rand()); }
}

struct item { int key; char tag[3]; };

static int cmp_item(const void *a, const void *b)
{
    int x = ((const struct item *)a)->key, y = ((const struct item *)b)->key;
    return (x > y) - (x < y);
}

static int cmp_byte(const void *a, const void *b)
{
    return *(const unsigned char *)a - *(const unsigned char *)b;
}

static void test_sort(void)
{
    static struct item v[200];
    srand(1);
    for (size_t n = 0; n <= 200; n++)
        for (int mode = 0; mode < 4; mode++) {
            long sum = 0, after = 0;
            for (size_t i = 0; i < n; i++) {
                v[i].key = mode == 0 ? rand() % 50 : mode == 1 ? (int)i
                         : mode == 2 ? (int)(n - i) : 3;
                v[i].tag[1] = (char)(v[i].key * 3);
                sum += v[i].key;
            }
            qsort(v, n, sizeof *v, cmp_item);
            for (size_t i = 0; i < n; i++) {
                struct item *hit = bsearch(&v[i], v, n, sizeof *v, cmp_item);
                CHECK(!i || v[i - 1].key <= v[i].key);
                CHECK(v[i].tag[1] == (char)(v[i].key * 3));
                CHECK(hit && hit->key == v[i].key);
                after += v[i].key;
            }
            CHECK(sum == after);
        }
    v[0].key = 10; v[1].key = 20; v[2].key = 30;
    for (int k = 5; k < 40; k += 10) {
        struct item key = { k, "" };
        CHECK(!bsearch(&key, v, 3, sizeof *v, cmp_item));
    }
    { unsigned char b[] = { 3, 1, 2 }; qsort(b, 3, 1, cmp_byte);
      CHECK(b[0] == 1 && b[1] == 2 && b[2] == 3); }
}

static _Alignas(16) unsigned char arena[0xF000];
static void do_free(void *p) { free(p); }
static void do_realloc(void *p) { p = realloc(p, 4); (void)p; }

static void test_malloc(void)
{
    enum { SLOTS = 64 };
    static struct { unsigned char *p; size_t n; unsigned char fill; } s[SLOTS];
    size_t whole, initial;
    void *p, *q, *r;

    __evo_crt_state.heap_low = arena + 3;               /* unaligned bounds */
    __evo_crt_state.heap_high = arena + sizeof arena - 5;
    initial = evo_heap_free();
    whole = evo_heap_largest_free();
    CHECK(whole == initial && whole > sizeof arena - 64);

    /* The reported maximum is exact, and all of it comes back. */
    p = malloc(whole);
    CHECK(p && !evo_heap_free());
    errno = 0;
    CHECK(!malloc(1) && errno == ENOMEM);
    free(p);
    CHECK(!malloc(whole + 1) && evo_heap_free() == initial);

    p = malloc(0); q = malloc(0);
    CHECK(p && q && p != q);
    free(p); free(q); free(NULL);
    errno = 0;
    CHECK(!malloc(SIZE_MAX) && !malloc(SIZE_MAX - 7) && !malloc(PTRDIFF_MAX));
    CHECK(!calloc(SIZE_MAX / 2, 3) && errno == ENOMEM);

    /* Merging in either order, and reuse of the first gap. */
    p = malloc(100); q = malloc(100); r = malloc(100);
    free(p); free(r); free(q);
    CHECK(evo_heap_largest_free() == whole);
    p = malloc(100); q = malloc(100);
    free(p);
    CHECK(malloc(50) == p);
    free(p); free(q);

    /* realloc grows in place, moves when blocked, and shrinks. */
    p = malloc(40); memset(p, 0x5A, 40);
    CHECK(realloc(p, 400) == p);
    q = malloc(8);
    r = realloc(p, 800);
    CHECK(r && r != p && ((unsigned char *)r)[39] == 0x5A);
    CHECK(realloc(r, 16) == r);
    CHECK(!realloc(r, sizeof arena) && ((unsigned char *)r)[15] == 0x5A);
    CHECK(!realloc(r, SIZE_MAX) && ((unsigned char *)r)[0] == 0x5A);
    CHECK(!realloc(r, 0));
    free(q);
    CHECK(evo_heap_free() == initial && evo_heap_largest_free() == whole);

    /* Invalid frees are caught. */
    p = malloc(24); q = malloc(24);
    free(p);
    CHECK(host_aborts(do_free, p) && host_aborts(do_realloc, p));
    free(q);
    CHECK(host_aborts(do_free, q));
    p = malloc(24);
    CHECK(host_aborts(do_free, (char *)p + 8) && host_aborts(do_free, (char *)p + 1));
    free(p);

    /* Random workload: contents survive and blocks never overlap. */
    srand(99);
    for (int step = 0; step < 200000; step++) {
        int i = rand() % SLOTS;
        size_t n = (size_t)(rand() % 2000);
        unsigned op = (unsigned)rand() % 4;
        for (size_t k = 0; k < s[i].n; k++) CHECK(s[i].p[k] == s[i].fill);
        if (s[i].p && op == 0) {
            unsigned char *np = realloc(s[i].p, n + 1);
            size_t keep = n + 1 < s[i].n ? n + 1 : s[i].n;
            if (!np) continue;
            for (size_t k = 0; k < keep; k++) CHECK(np[k] == s[i].fill);
            s[i].p = np;
        } else {
            free(s[i].p);
            s[i].p = op == 1 ? calloc(1, n + 1) : malloc(n + 1);
            if (!s[i].p) { s[i].n = 0; continue; }
            if (op == 1) for (size_t k = 0; k <= n; k++) CHECK(!s[i].p[k]);
        }
        CHECK(((uintptr_t)s[i].p & 7) == 0);
        CHECK(s[i].p > arena && s[i].p + n + 1 <= arena + sizeof arena - 5);
        s[i].n = n + 1;
        s[i].fill = (unsigned char)rand();
        memset(s[i].p, s[i].fill, s[i].n);
    }
    for (int i = 0; i < SLOTS; i++) free(s[i].p);
    CHECK(evo_heap_free() == initial && evo_heap_largest_free() == whole);

    p = strdup("dup"); q = strndup("duplicate", 3);
    CHECK(!strcmp(p, "dup") && !strcmp(q, "dup"));
    free(p); free(q);
}

#define SAME(...) do { \
    char w_[256], g_[256]; \
    int wn_ = host_snprintf(w_, sizeof w_, __VA_ARGS__); \
    int gn_ = snprintf(g_, sizeof g_, __VA_ARGS__); \
    if (wn_ != gn_ || strcmp(w_, g_)) { \
        host_log(w_); host_log(g_); host_fail(__FILE__, __LINE__, #__VA_ARGS__); } \
} while (0)

#pragma GCC diagnostic ignored "-Wformat"
static void test_printf(void)
{
    char b[8];

    SAME("plain %% text");
    SAME("[%d][%5d][%-5d][%05d][%+d][% d][%.3d]", 42, -42, 42, -42, 42, 42, 7);
    SAME("[%i][%u][%x][%X][%#x][%o][%#o]", INT_MIN, UINT_MAX, 0xbeefu, 0xBEEFu, 255u, 8u, 8u);
    SAME("[%hhd][%hd][%hhu][%hu]", 300, 70000, 300, 70000);
    SAME("[%ld][%lu][%lx]", LONG_MIN, ULONG_MAX, ULONG_MAX);
    SAME("[%lld][%llu][%llx]", LLONG_MIN, ULLONG_MAX, 0x123456789abcdefULL);
    SAME("[%zu][%zd][%td][%jd]", (size_t)77, (ptrdiff_t)-7, (ptrdiff_t)9, (intmax_t)-1);
    SAME("[%c][%3c][%-3c]", 'a', 'b', 'c');
    SAME("[%s][%6s][%-6s][%.2s][%.*s][%*s]", "abc", "abc", "abc", "abc", 1, "xyz", -5, "q");
    SAME("[%.0d][%5.3d][%08.3d]", 0, 7, 7);
#if EVO_PRINTF_FLOAT
    SAME("[%f][%.2f][%8.3f][%-8.1f][%08.2f][%+.1f]", 3.14159265, -2.5, 1.0 / 3, 9.96, -1.5, 0.35);
    SAME("[%.0f][%.10f][%.12f]", 2.75, 1.0 / 7, 123.456789012);
    SAME("[%f][%.6f]", 0.0, 0.00012345);
    /* This nanoprintf formats %e and %g as %f, and huge values as "err". */
    CHECK(snprintf(b, sizeof b, "%.1e", 12.52) == 4 && !strcmp(b, "12.5"));
    CHECK(snprintf(b, sizeof b, "%f", 1e300) == 3 && !strcmp(b, "err"));
    /* nanoprintf rounds exact ties away from zero; glibc rounds to even. */
    CHECK(snprintf(b, sizeof b, "%.1f", 0.25) == 3 && !strcmp(b, "0.3"));
#endif
    CHECK(snprintf(b, 4, "%s", "abcdef") == 6 && !strcmp(b, "abc"));
    b[0] = '!';
    CHECK(snprintf(b, 0, "%d", 1234) == 4 && b[0] == '!');
    CHECK(snprintf(NULL, 0, "%d", 1234) == 4);
    CHECK(snprintf(b, 1, "xy") == 2 && !b[0]);
    CHECK(sprintf(b, "%03d", 5) == 3 && !strcmp(b, "005"));
}


static void test_extended_string(void)
{
    char buf[32], out[8], *p;
    static const char bytes[] = { 'a', 0, 'b', 'c', 0, 'd' };
    const char h[] = "ababa";

    CHECK(memrchr(bytes, 0, 6) == bytes + 4);
    CHECK(memrchr(bytes, 'd', 6) == bytes + 5 && !memrchr(bytes, 'd', 5));
    memset(out, 0x5A, sizeof out);
    CHECK(memccpy(out, "abcxyz", 'c', 6) == out + 3 && out[3] == 0x5A);
    CHECK(!memcmp(out, "abc", 3));
    CHECK(!memccpy(out, "abc", 'z', 3) && !memcmp(out, "abc", 3));
    CHECK(mempcpy(out, "1234", 4) == out + 4);
    CHECK(memmem(h, 5, "ba", 2) == h + 1 && memmem(h, 5, "", 0) == h);
    CHECK(!memmem(h, 2, "aba", 3));
    CHECK(memrmem(h, 5, "ba", 2) == h + 3 && memrmem(h, 5, "", 0) == h + 5);
    CHECK(!memrmem(h, 5, "zz", 2) && !memrmem(h, 2, "abc", 3));
    bzero(out, sizeof out);
    for (size_t i = 0; i < sizeof out; i++) CHECK(out[i] == 0);
    { char src[] = "1234", dst[] = "xxxx"; swab(src, dst, 4);
      CHECK(!memcmp(dst, "2143", 4));
      memcpy(dst, "xxxx", 5); swab("abc", dst, 3);
      CHECK(dst[0] == 'b' && dst[1] == 'a' && dst[2] == 'x');
      memcpy(dst, "xxxx", 5); swab("abc", dst, 0);
      CHECK(!memcmp(dst, "xxxx", 4));
      swab("abc", dst, -1); CHECK(!memcmp(dst, "xxxx", 4)); }
    CHECK(stpcpy(buf, "abc") == buf + 3 && !strcmp(buf, "abc"));
    CHECK(stpncpy(buf, "abcdef", 4) == buf + 4 && !memcmp(buf, "abcd", 4));
    memset(buf, 'x', 8);
    CHECK(stpncpy(buf, "ab", 5) == buf + 2 && buf[2] == 0 && buf[4] == 0 && buf[5] == 'x');
    CHECK(strchrnul("abc", 'z') == strchr("abc", 0));
    CHECK(strchrnul("abc", 'b')[0] == 'b');
    CHECK(!strcasecmp("AbC", "aBc") && strcasecmp("a", "B") < 0);
    CHECK(!strncasecmp("AbC", "aBd", 2) && strncasecmp("AbC", "aBd", 3) < 0);
    { const char *hs = "Hello World";
      CHECK(strcasestr(hs, "WORLD") == hs + 6 && strcasestr(hs, "") == hs);
      CHECK(!strcasestr(hs, "z")); }
    CHECK(strrstr(h, "ba") == h + 3 && strrstr(h, "ab") == h + 2);
    CHECK(strrstr(h, "") == h + 5 && !strrstr(h, "z"));
    CHECK(!strcoll("abc", "abc") && strcoll("a", "b") < 0);
    CHECK(strxfrm(buf, "hello", sizeof buf) == 5 && !strcmp(buf, "hello"));
    CHECK(strxfrm(buf, "hello", 3) == 5 && !strcmp(buf, "he"));
    CHECK(strxfrm(NULL, "hello", 0) == 5);
    strcpy(buf, ",a,,b;c,");
    p = buf;
    CHECK(!strcmp(strsep(&p, ",;"), "") && p == buf + 1);
    CHECK(!strcmp(strsep(&p, ",;"), "a") && p == buf + 3);
    CHECK(!strcmp(strsep(&p, ",;"), "") && p == buf + 4);
    CHECK(!strcmp(strsep(&p, ",;"), "b") && p == buf + 6);
    CHECK(!strcmp(strsep(&p, ",;"), "c") && p == buf + 8);
    CHECK(!strcmp(strsep(&p, ",;"), "") && p == NULL);
    CHECK(strsep(&p, ",;") == NULL);

    {
        char *ap = NULL;
        CHECK(asprintf(&ap, "%d-%s", 42, "ok") == 5 && !strcmp(ap, "42-ok"));
        free(ap);
        ap = NULL;
        CHECK(asprintf(&ap, "%s", "") == 0 && ap && !*ap);
        free(ap);
        CHECK(asprintf(NULL, "%s", "x") < 0);
    }
}

static void test_extended_stdlib(void)
{
    char *end;
    errno = 0;
    CHECK(strtoll("1234567890123x", &end, 10) == 1234567890123LL && *end == 'x');
    CHECK(strtoll("9223372036854775807", NULL, 10) == LLONG_MAX && errno == 0);
    errno = 0;
    CHECK(strtoll("9223372036854775808", NULL, 10) == LLONG_MAX && errno == ERANGE);
    errno = 0;
    CHECK(strtoll("-9223372036854775808", NULL, 10) == LLONG_MIN && errno == 0);
    errno = 0;
    CHECK(strtoll("-9223372036854775809", NULL, 10) == LLONG_MIN && errno == ERANGE);
    errno = 0;
    CHECK(strtoull("18446744073709551615", NULL, 10) == ULLONG_MAX && errno == 0);
    errno = 0;
    CHECK(strtoull("18446744073709551616", NULL, 10) == ULLONG_MAX && errno == ERANGE);
    CHECK(strtoull("-1", NULL, 10) == ULLONG_MAX);
    CHECK(strtoll("0x7fffffffffffffff", NULL, 16) == LLONG_MAX);
    CHECK(atoll("-9223372036854775808") == LLONG_MIN);
    CHECK(atoll("1234567890123") == 1234567890123LL);
    { lldiv_t d = lldiv(-1000000000000LL, 7);
      CHECK(d.quot == -142857142857LL && d.rem == -1); }
    { intmax_t a = imaxabs((intmax_t)-5); imaxdiv_t d = imaxdiv((intmax_t)-7, 2);
      CHECK(a == 5 && d.quot == -3 && d.rem == -1);
      CHECK(strtoimax("-42", NULL, 10) == -42 && strtoumax("42", NULL, 10) == 42); }
}

static void test_bit_helpers(void)
{
    unsigned char uc = 0xF0;
    unsigned short us = 0x8000;
    unsigned int ui = 0xAAAAAAAAu;
    unsigned long long ull = 0x8000000000000000ULL;
    char b[32];

    CHECK(stdc_leading_zeros(uc) == 0 && stdc_leading_zeros((unsigned char)0) == 8);
    CHECK(stdc_leading_zeros((unsigned char)1) == 7 && stdc_leading_ones(uc) == 4);
    CHECK(stdc_trailing_zeros(uc) == 4 && stdc_trailing_ones(uc) == 0);
    CHECK(stdc_trailing_ones((unsigned char)0x0F) == 4);
    CHECK(stdc_first_leading_zero(uc) == 5 && stdc_first_leading_zero((unsigned char)0xFF) == 0);
    CHECK(stdc_first_leading_one((unsigned char)0x0F) == 5);
    CHECK(stdc_first_trailing_zero(uc) == 1 && stdc_first_trailing_zero((unsigned char)0xFF) == 0);
    CHECK(stdc_first_trailing_one(uc) == 5);
    CHECK(stdc_count_ones(ui) == 16 && stdc_count_zeros(uc) == 4);
    CHECK(stdc_has_single_bit(us) && !stdc_has_single_bit(ui));
    CHECK(stdc_bit_width((unsigned char)0) == 0 && stdc_bit_width((unsigned char)1) == 1);
    CHECK(stdc_bit_width((unsigned char)0x80) == 8 && stdc_bit_width(ull) == 64);
    CHECK(stdc_leading_zeros(ull) == 0 && stdc_trailing_zeros(ull) == 63);
    CHECK(stdc_bit_floor((unsigned char)200) == 128);
    CHECK(stdc_bit_ceil((unsigned char)0) == 1 && stdc_bit_ceil((unsigned char)1) == 1);
    CHECK(stdc_bit_ceil((unsigned char)65) == 128 && stdc_bit_ceil((unsigned char)128) == 128);
    CHECK(stdc_bit_ceil((unsigned int)9) == 16);
    CHECK(stdc_bit_floor(ull) == ull && stdc_bit_floor(0u) == 0);
    CHECK(stdc_bit_ceil(0x8000000000000000ULL) == 0x8000000000000000ULL);
    CHECK(stdc_count_ones((unsigned long)~0UL) == sizeof(unsigned long) * 8);
    CHECK(stdc_leading_zeros((unsigned long)1) == sizeof(unsigned long) * 8 - 1);
    CHECK(stdc_bit_floor((unsigned long)0x12345678UL) ==
          (1UL << (stdc_bit_width((unsigned long)0x12345678UL) - 1)));

    CHECK(bswap_16(0x1234) == 0x3412);
    CHECK(bswap_32(0x12345678u) == 0x78563412u);
    CHECK(bswap_64(0x0123456789abcdefULL) == 0xefcdab8967452301ULL);

    { int r; CHECK(!ckd_add(&r, 1, 2) && r == 3);
      CHECK(ckd_add(&r, INT_MAX, 1) && r == INT_MIN);
      CHECK(ckd_sub(&r, INT_MIN, 1) && r == INT_MAX);
      CHECK(!ckd_mul(&r, 1000, 1000) && r == 1000000);
      CHECK(ckd_mul(&r, INT_MAX, 2)); }
    { int *p = alloca(4 * sizeof *p); p[0] = 7; CHECK(p[0] == 7); }
    CHECK(snprintf(b, sizeof b, "%" PRId64 " %" PRIx32, (int64_t)-5, (uint32_t)0xbeef)
          == 7 && !strcmp(b, "-5 beef"));
}

/* Console: a fake screen where each cell records its last glyph. The top-left
 * pixel of every cell mirrors the glyph so that scrolling can be observed. */
static u16 pixels[320 * 240];
static int clears, presents;
static unsigned last_first, last_rows;

static void fake_clear(u16 c)
{
    for (int i = 0; i < 320 * 240; i++) pixels[i] = c;
    clears++;
}
static void fake_fill(int x, int y, int w, int h, u16 c)
{
    CHECK(x >= 0 && y >= 0 && x + w <= 320 && y + h <= 240);
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) pixels[j * 320 + i] = c;
}
static void fake_text(int x, int y, const char *s, u16 color, int scale)
{
    (void)color;
    CHECK(scale == 1 && x >= 0 && x + 8 <= 320 && y >= 0 && y + 8 <= 240);
    pixels[y * 320 + x] = (u16)(unsigned char)*s;
}
static void fake_present(void) { last_first = 0; last_rows = 240; presents++; }
static void fake_rows(u32 first, u32 rows)
{
    CHECK(rows && first + rows <= 240);
    last_first = first; last_rows = rows; presents++;
}
static int cell(int c, int r) { return pixels[(r * 10 + 1) * 320 + c * 8]; }

static void test_console(void)
{
    static AppAPI api;
    int before;
    api.fb = pixels;
    api.clear = fake_clear;
    api.fill_rect = fake_fill;
    api.draw_text = fake_text;
    api.present = fake_present;
    api.present_rows = fake_rows;
    api.api_version = 5;
    __evo_crt_state.api = &api;

    evo_console_clear();
    CHECK(clears == 1 && presents == 1 && last_rows == 240);
    CHECK(printf("a%db\n", 5) == 4 && presents == 2 && last_first == 0 && last_rows == 10);
    CHECK(cell(0, 0) == 'a' && cell(1, 0) == '5' && cell(2, 0) == 'b');
    CHECK(puts("x\ty") == 0 && cell(0, 1) == 'x' && cell(8, 1) == 'y');
    CHECK(putchar('z') == 'z' && cell(0, 2) == 'z' && last_first == 20);
    putchar('\b'); putchar('w'); CHECK(cell(0, 2) == 'w');
    printf("12\rV"); CHECK(cell(0, 2) == 'V' && cell(1, 2) == '1');

    /* A line of exactly 40 characters does not produce an empty line. */
    evo_console_at(0, 5);
    for (int i = 0; i < 40; i++) putchar('A' + i % 26);
    puts(""); putchar('n');
    CHECK(cell(39, 5) == 'A' + 39 % 26 && cell(0, 6) == 'n');
    evo_console_at(39, 7); printf("pq"); CHECK(cell(39, 7) == 'p' && cell(0, 8) == 'q');

    /* The bottom row stays in use; only the next line scrolls. */
    evo_console_at(0, 22);
    printf("r\ns\n");
    CHECK(cell(0, 22) == 'r' && cell(0, 23) == 's');
    printf("t");
    CHECK(cell(0, 21) == 'r' && cell(0, 22) == 's' && cell(0, 23) == 't' && last_rows == 240);
    printf("\n\nu");
    CHECK(cell(0, 21) == 't' && cell(0, 22) == 0xFFFF && cell(0, 23) == 'u');

    evo_console_at(-5, 99); putchar('k'); CHECK(cell(0, 23) == 'k');
    evo_console_autopresent(0);
    before = presents;
    evo_console_at(0, 3); printf("m\nm"); CHECK(presents == before);
    evo_console_present();
    CHECK(presents == before + 1 && last_first == 30 && last_rows == 20);
    evo_console_present(); CHECK(presents == before + 1);
    evo_console_autopresent(1);

    api.api_version = 3;                        /* no present_rows */
    api.present_rows = NULL;
    putchar('o'); CHECK(presents == before + 2 && last_rows == 240);
    evo_console_color(1, 2); evo_console_at(3, 3); putchar(' ');
    CHECK(pixels[30 * 320 + 24] == 2);
    evo_printf_at(16, 11, 0, 1, "%c", 'Q'); CHECK(cell(2, 1) == 'Q');
}


static unsigned char held_raw[256];
static unsigned long fake_ticks = 12345;
static unsigned fake_hour = 7, fake_minute = 28;
static int fake_key_down(u16 key)
{
    return key < 256 ? held_raw[key] : 0;
}
static u32 fake_ticks_fn(void) { return (u32)fake_ticks; }
static void fake_get_time(u32 *h, u32 *m) { *h = fake_hour; *m = fake_minute; }

static u16 queued[4];
static unsigned queued_count;
static u16 fake_poll_key(void)
{
    if (!queued_count) return 0;
    u16 key = queued[0];
    queued_count--;
    for (unsigned i = 0; i < queued_count; i++) queued[i] = queued[i + 1];
    return key;
}
static u32 fake_time;
static u32 keys_ticks(void) { return fake_time; }
static u16 fake_power_off(void) { return K_CLEAR; }
static u16 late_key;
static void fake_delay_ms(u32 ms)       /* the OS queues the press, then the key goes up */
{
    fake_time += ms;
    if (late_key) { held_raw[late_key] = 0; queued[0] = late_key; queued_count = 1; late_key = 0; }
}

static void test_keys(void)
{
    AppAPI api;
    EvoKeys k;
    memset(&api, 0, sizeof api);
    memset(&k, 0, sizeof k);
    memset(held_raw, 0, sizeof held_raw);
    api.key_down = fake_key_down;
    api.poll_key = fake_poll_key;
    api.ticks = keys_ticks;
    fake_time = 5000;

    held_raw[K_ENTER] = 1;              /* still down from the launcher */
    evo_keys_scan(&api, &k);
    CHECK(evo_key_held(&k, K_ENTER) && !evo_key_pressed(&k, K_ENTER));
    held_raw[K_ENTER] = 0;
    held_raw[K_UP] = held_raw[64] = 1;
    queued[0] = K_UP; queued_count = 1; /* the event of a held key is no tap */
    evo_keys_scan(&api, &k);
    CHECK(evo_key_released(&k, K_ENTER) && evo_key_pressed(&k, K_UP) && evo_key_held(&k, 64));
    evo_keys_scan(&api, &k);
    CHECK(evo_key_held(&k, K_UP) && !evo_key_pressed(&k, K_UP));
    CHECK(!evo_key_held(&k, 0) && !evo_key_held(&k, 65));

    memset(held_raw, 0, sizeof held_raw);
    fake_time += 20;
    queued[0] = K_UP; queued_count = 1; /* late repeat of a key that just went up */
    evo_keys_scan(&api, &k);
    CHECK(evo_key_released(&k, K_UP) && !queued_count);

    queued[0] = K_D1; queued[1] = K_D1; queued_count = 2;   /* two quick taps */
    fake_time += 500;
    evo_keys_scan(&api, &k);
    CHECK(evo_key_pressed(&k, K_D1) && queued_count == 1);
    evo_keys_scan(&api, &k);
    evo_keys_scan(&api, &k);
    CHECK(evo_key_released(&k, K_D1) && !queued_count);

    queued[0] = K_CLEAR; queued_count = 1;
    evo_keys_scan(&api, &k);
    CHECK(evo_key_pressed(&k, K_CLEAR) && !k.quit);

    /* A press the scan saw first does not reach the menu that it opens. */
    api.delay_ms = fake_delay_ms;
    fake_time += 500;
    held_raw[K_ENTER] = 1;
    evo_keys_scan(&api, &k);
    CHECK(evo_key_pressed(&k, K_ENTER));
    late_key = K_ENTER;
    evo_keys_settle(&api, &k);
    CHECK(!held_raw[K_ENTER] && !queued_count);
    held_raw[K_ENTER] = 1;              /* this one closed the menu */
    evo_keys_scan(&api, &k);
    CHECK(evo_key_held(&k, K_ENTER) && !evo_key_pressed(&k, K_ENTER));
    held_raw[K_ENTER] = 0;

    api.poll_key = fake_power_off;
    evo_keys_settle(&api, &k);          /* does not wait forever */
    evo_keys_scan(&api, &k);
    CHECK(k.quit);
}

static void test_blit8(void)
{
    static u16 fb[320 * 240 + 1], palette[256];
    static u8 src[4 * 12] __attribute__((aligned(4)));
    AppAPI api;
    memset(&api, 0, sizeof api);
    for (int i = 0; i < 256; i++) palette[i] = (u16)(i * 257);
    for (int i = 0; i < 48; i++) src[i] = (u8)(i * 5 + 1);
    for (int x = 4; x < 8; x++) {       /* aligned and unaligned paths agree */
        memset(fb, 0, sizeof fb);
        api.fb = fb;
        fb_blit8(&api, x, 2, 7, 4, src, 12, palette);
        for (int row = 0; row < 6; row++)
            for (int i = 0; i < 9; i++)
                CHECK(fb[(row + 1) * 320 + x - 1 + i] ==
                      (row >= 1 && row <= 4 && i >= 1 && i <= 7 ?
                       palette[src[(row - 1) * 12 + i - 1]] : 0));
    }
}

static void test_keypadc(void)
{
    AppAPI api;
    memset(&api, 0, sizeof api);
    api.api_version = 5;
    api.key_down = fake_key_down;
    api.poll_key = fake_poll_key;
    api.ticks = keys_ticks;
    __evo_crt_state.api = &api;
    memset(held_raw, 0, sizeof held_raw);

    kb_Reset();
    CHECK(kb_Config == 0 && kb_GetMode() == MODE_0_IDLE);
    kb_Config = 0x80;
    kb_SetMode(MODE_1_INDISCRIMINATE);
    CHECK(kb_Config == 0x81 && kb_GetMode() == MODE_1_INDISCRIMINATE);
    kb_SetMode(MODE_0_IDLE);

    held_raw[K_D0] = 1;        /* group 3, bit 0 */
    held_raw[K_D1] = 1;        /* group 3, bit 1 */
    held_raw[K_ENTER] = 1;     /* group 6, bit 0 */
    kb_Scan();
    CHECK(api.key_down(K_D0) == 1);
    CHECK(kb_Data[3] == 3);
    CHECK(kb_Key0 == 0x301 && kb_Key1 == 0x302);
    CHECK(kb_IsDown(kb_Key0) && kb_IsDown(kb_Key1));
    /* The operators are one place further on the Evo than on the CE. */
    static const struct { u16 key; kb_lkey_t ce; } MOVED[] = {
        { K_ADD, kb_KeyAdd }, { K_SUB, kb_KeySub }, { K_MUL, kb_KeyMul }, { K_DIV, kb_KeyDiv },
        { K_POW, kb_KeyPower }, { K_CLEAR, kb_KeyClear }, { K_MATH, kb_KeyMath }, { K_NEG, kb_KeyChs } };
    for (unsigned i = 0; i < sizeof MOVED / sizeof *MOVED; i++) {
        memset(held_raw, 0, sizeof held_raw);
        held_raw[MOVED[i].key] = 1;
        kb_Scan();
        unsigned down = 0;
        for (unsigned g = 1; g < 8; g++) down += (unsigned)__builtin_popcount(kb_Data[g]);
        CHECK(kb_IsDown(MOVED[i].ce) && down == 1);
    }
    memset(held_raw, 0, sizeof held_raw);
    held_raw[K_D0] = held_raw[K_D1] = held_raw[K_ENTER] = 1;
    kb_Scan();
    CHECK(!kb_IsDown(kb_Key2) && kb_IsDown(kb_KeyEnter));
    CHECK(kb_Data[3] == ((1u << 0) | (1u << 1)));
    CHECK(kb_Data[6] == (1u << 0));
    CHECK(kb_Data[1] == 0 && kb_Data[2] == 0 && kb_Data[4] == 0);
    CHECK(kb_ScanGroup(3) == 3 && kb_ScanGroup(6) == 1 && kb_ScanGroup(0) == 0);
    CHECK(kb_AnyKey() == 3);

    /* Group 7 arrows: raw 1..4 map to down/left/right/up. */
    memset(held_raw, 0, sizeof held_raw);
    held_raw[K_DOWN] = held_raw[K_UP] = 1;
    kb_Scan();
    CHECK(kb_Data[7] == ((1u << 0) | (1u << 3)));
    CHECK(!kb_AnyKey() || kb_Data[7]);

    /* Mode 3 continuously rescans on kb_Data access; mode 2 scans once. */
    memset(held_raw, 0, sizeof held_raw);
    kb_Reset();
    kb_SetMode(MODE_3_CONTINUOUS);
    kb_Data; /* pointer access alone does not scan in mode 3? our contract does */
    held_raw[K_D2] = 1;
    CHECK(kb_Data[4] == (1u << 1));
    held_raw[K_D2] = 0;
    held_raw[K_D3] = 1;
    CHECK(kb_Data[5] == (1u << 1));

    kb_Reset();
    kb_SetMode(MODE_2_SINGLE);
    held_raw[K_D4] = 1;
    CHECK(kb_Data[3] == (1u << 2));
    CHECK(kb_GetMode() == MODE_0_IDLE);
    held_raw[K_D4] = 0;
    held_raw[K_D5] = 1;
    CHECK(kb_Data[3] == (1u << 2)); /* no rescan after single */
}

static int gfx_present_calls;
static u32 gfx_time, gfx_waited;
static u32 gfx_ticks(void) { return gfx_time; }
static void gfx_delay(u32 ms) { gfx_time += ms; gfx_waited += ms; }
static void gfx_present(void) { gfx_present_calls++; }
static u16 expected_color(uint8_t idx)
{
    uint16_t p = gfx_palette[idx];
    return (u16)(((p & 0x7FE0u) << 1) | ((p >> 15) << 5) | (p & 0x1Fu));
}

#define drawn (&gfx_vbuffer[0][0])

static void clear_pixels(u16 color) { for (int i = 0; i < 320 * 240; i++) pixels[i] = color; }

static void test_graphx(void)
{
    static AppAPI api;
    static uint8_t spr_data[2 + 2 * 2] = { 2, 2, 1, 2, 3, 4 };
    static uint8_t spr2_data[2 + 2 * 2] = { 2, 2, 8, 9, 10, 11 };
    static uint8_t tile0_data[2 + 2 * 2] = { 2, 2, 5, 5, 5, 5 };
    static uint8_t tile1_data[2 + 2 * 2] = { 2, 2, 8, 9, 10, 11 };
    gfx_sprite_t *spr = (gfx_sprite_t *)spr_data;
    gfx_sprite_t *spr2 = (gfx_sprite_t *)spr2_data;
    gfx_sprite_t *tile0 = (gfx_sprite_t *)tile0_data;
    gfx_sprite_t *tile1 = (gfx_sprite_t *)tile1_data;
    gfx_sprite_t *tiles[2] = { tile0, tile1 };
    uint8_t map[4] = { 0, 1, 0, 1 };
    gfx_tilemap_t tm;

    memset(&api, 0, sizeof api);
    api.fb = pixels;
    api.present = gfx_present;
    api.ticks = gfx_ticks;
    api.delay_ms = gfx_delay;
    api.clear = clear_pixels;
    api.api_version = 5;
    __evo_crt_state.api = &api;
    memset(pixels, 0, sizeof pixels);

    gfx_Begin();
    CHECK(gfx_palette[0] == 0x0000 && gfx_palette[1] == 0x0081);
    CHECK(gfx_palette[15] == 0x078F && gfx_palette[255] == 0xFFFF);
    CHECK(gfx_RGBTo1555(255, 255, 255) == 0x7FFF);
    gfx_SetColor(5);
    gfx_FillScreen(5);
    CHECK(drawn[0] == 5 && drawn[320 * 240 - 1] == 5);
    CHECK(gfx_GetPixel(0, 0) == 5 && gfx_GetPixel(319, 239) == 5);

    gfx_SetColor(9);
    gfx_FillScreen(5);
    gfx_FillRectangle(2, 3, 4, 5);
    CHECK(drawn[3 * 320 + 2] == 9);
    CHECK(drawn[7 * 320 + 5] == 9);
    CHECK(drawn[8 * 320 + 2] == 5);
    CHECK(drawn[3 * 320 + 6] == 5);

    /* Sprites, transparency, clipping, flip, and pixel reads. */
    gfx_FillScreen(9);
    gfx_SetTransparentColor(2);
    gfx_TransparentSprite(spr, 1, 1);
    CHECK(drawn[1 * 320 + 1] == 1);
    CHECK(drawn[1 * 320 + 2] == 9); /* index 2 transparent */
    CHECK(drawn[2 * 320 + 1] == 3);
    CHECK(drawn[2 * 320 + 2] == 4);
    gfx_SetTransparentColor(1);
    gfx_Sprite(spr, 319, 239); /* clips to a single pixel */
    CHECK(drawn[239 * 320 + 319] == 1);

    gfx_SetTransparentColor(255);
    gfx_FillScreen(0);
    gfx_SetColor(4);
    gfx_SetClipRegion(2, 2, 5, 5);
    gfx_FillRectangle(0, 0, 10, 10);
    CHECK(drawn[1 * 320 + 1] == 0);
    CHECK(drawn[2 * 320 + 2] == 4);
    CHECK(drawn[4 * 320 + 4] == 4);
    CHECK(drawn[5 * 320 + 5] == 0);
    { gfx_region_t r = { 0, 0, 100, 100 };
      CHECK(gfx_GetClipRegion(&r) && r.xmin == 2 && r.ymin == 2 &&
            r.xmax == 5 && r.ymax == 5); }
    { gfx_region_t r = { 10, 10, 20, 20 }; CHECK(!gfx_GetClipRegion(&r)); }

    gfx_SetClipRegion(0, 0, GFX_LCD_WIDTH, GFX_LCD_HEIGHT);
    gfx_FillScreen(0);
    gfx_SetColor(6);
    gfx_HorizLine(1, 1, 3);
    gfx_VertLine(5, 1, 3);
    CHECK(drawn[1 * 320 + 1] == 6 &&
          drawn[1 * 320 + 4] == 0 &&
          drawn[3 * 320 + 5] == 6);
    gfx_Line(0, 0, 5, 5);
    CHECK(drawn[5 * 320 + 5] == 6);
    gfx_Circle(10, 10, 3);
    CHECK(drawn[7 * 320 + 10] == 6);
    gfx_FillTriangle(20, 20, 22, 20, 21, 22);
    CHECK(drawn[21 * 320 + 21] == 6);

    gfx_SetTransparentColor(255);
    gfx_FillScreen(0);
    gfx_ScaledSprite_NoClip(spr, 10, 10, 2, 2);
    CHECK(drawn[10 * 320 + 10] == 1);
    CHECK(drawn[11 * 320 + 11] == 1);
    CHECK(drawn[12 * 320 + 10] == 3);
    CHECK(drawn[13 * 320 + 13] == 4);
    gfx_FlipSpriteX(spr, spr2);
    CHECK(spr2->data[0] == 2 && spr2->data[1] == 1 && spr2->data[2] == 4 && spr2->data[3] == 3);
    gfx_FlipSpriteY(spr, spr2);
    CHECK(spr2->data[0] == 3 && spr2->data[1] == 4 && spr2->data[2] == 1 && spr2->data[3] == 2);
    gfx_GetSprite(spr2, 10, 10);
    CHECK(spr2->data[0] == 1 && spr2->data[3] == 1);

    memset(&tm, 0, sizeof tm);
    tm.map = map; tm.tiles = tiles; tm.width = 2; tm.height = 2;
    tm.tile_width = 2; tm.tile_height = 2; tm.draw_width = 2; tm.draw_height = 2;
    tm.x_loc = 0; tm.y_loc = 0;
    CHECK(gfx_TilePtr(&tm, 3, 2) == &map[3]);
    CHECK(gfx_TilePtrMapped(&tm, 1, 0) == &map[1]);
    gfx_FillScreen(0);
    gfx_Tilemap_NoClip(&tm, 0, 0);
    CHECK(drawn[0] == 5 && drawn[3] == 9);
    gfx_SetTile(&tm, 0, 0, 1);
    CHECK(map[0] == 1 && gfx_GetTile(&tm, 0, 0) == 1);

    gfx_SetTextFGColor(7);
    gfx_SetTextBGColor(8);
    gfx_SetTextTransparentColor(255);
    gfx_SetTextScale(1, 1);
    gfx_PrintStringXY("Hi", 20, 30);
    unsigned hi = __evo_font_widths['H' - 32] + __evo_font_widths['i' - 32];
    CHECK(gfx_GetTextX() == 20 + (int)hi && gfx_GetTextY() == 30);
    CHECK(gfx_GetStringWidth("Hi") == hi && gfx_GetCharWidth('H') == __evo_font_widths['H' - 32]);
    gfx_SetMonospaceFont(6);
    gfx_SetFontHeight(7);
    gfx_SetFontData(NULL);
    gfx_SetFontSpacing(NULL);
    CHECK(gfx_present_calls == 0);
    gfx_SwapDraw();
    gfx_Blit(gfx_buffer);
    CHECK(gfx_present_calls == 2);
    gfx_End();
}

static void test_math_time(void)
{
    static AppAPI api;
    memset(&api, 0, sizeof api);
    api.api_version = 5;
    api.ticks = fake_ticks_fn;
    api.get_time = fake_get_time;
    __evo_crt_state.api = &api;
    CHECK(fabsf(-3.5f) == 3.5f && fabs(-2.0) == 2.0);
    CHECK(copysignf(2.0f, -1.0f) == -2.0f && copysign(2.0, 1.0) == 2.0);
    CHECK(fminf(1.0f, 2.0f) == 1.0f && fmaxf(1.0f, 2.0f) == 2.0f);
    CHECK(floorf(2.7f) == 2.0f && floorf(-2.1f) == -3.0f);
    CHECK(ceilf(2.1f) == 3.0f && ceilf(-2.7f) == -2.0f);
    CHECK(truncf(-2.7f) == -2.0f && roundf(2.5f) == 3.0f && roundf(-2.5f) == -3.0f);
    CHECK(lroundf(2.6f) == 3 && lround(-2.6) == -3);
    CHECK(fabsf(sqrtf(16.0f) - 4.0f) < 1e-5f);
    CHECK(sqrt(2.0) > 1.4142 && sqrt(2.0) < 1.4143);
    CHECK(fabsf(fmodf(5.5f, 2.0f) - 1.5f) < 1e-5f);
    CHECK(fabsf(sinf(0.0f)) < 1e-6f && fabsf(cosf(0.0f) - 1.0f) < 1e-6f);
    CHECK(fabsf(sinf(3.14159265f / 2.0f) - 1.0f) < 1e-4f);
    CHECK(fabsf(sin(M_PI / 2.0) - 1.0) < 1e-4);
    CHECK(fabsf(atan2f(1.0f, 1.0f) - 0.785398f) < 1e-4f);
    CHECK(fabsf(atan2f(0.0f, 0.0f)) < 1e-6f);
    CHECK(fabsf(atanf(1.0f) - 0.785398f) < 1e-4f);
    CHECK(fabsf(asinf(0.5f) - 0.523599f) < 1e-4f);
    CHECK(fabsf(acosf(0.5f) - 1.047198f) < 1e-4f);
    CHECK(fabsf(expf(0.0f) - 1.0f) < 1e-6f);
    CHECK(fabsf(expf(1.0f) - 2.71828f) < 1e-4f);
    CHECK(fabsf(logf(1.0f)) < 1e-6f && fabsf(logf(2.71828f) - 1.0f) < 1e-4f);
    CHECK(fabsf(log2f(8.0f) - 3.0f) < 1e-5f);
    CHECK(fabsf(log10f(1000.0f) - 3.0f) < 1e-5f);
    CHECK(fabsf(powf(2.0f, 10.0f) - 1024.0f) < 1e-2f);
    CHECK(fabsf(powf(0.0f, 0.0f) - 1.0f) < 1e-6f);
    CHECK(exp(0.0) == 1.0 && fabs(log(exp(0.7)) - 0.7) < 1e-4);
    { int e = 0; CHECK(fabsf(ldexpf(0.75f, 4) - 12.0f) < 1e-6f);
      CHECK(ldexp(1.5, 3) == 12.0);
      CHECK(fabsf(frexpf(12.0f, &e) - 0.75f) < 1e-6f && e == 4);
      CHECK(fabs(frexp(12.0, &e) - 0.75) < 1e-6 && e == 4); }

    fake_ticks = 12345;
    CHECK(CLOCKS_PER_SEC == 1000 && clock() == 12345);
    CHECK(time(NULL) == 7UL * 3600UL + 28UL * 60UL);
    fake_ticks += 2500;
    CHECK(time(NULL) == 7UL * 3600UL + 28UL * 60UL + 2UL);
    CHECK(difftime(100, 40) == 60);
}

static void test_compression(void)
{
    static const uint8_t c_a[] = { 0x41, 0x80, 0x00, 0x00 };
    static const uint8_t c_a6[] = { 0x41, 0x92, 0x00, 0x00, 0x00 };
    static const uint8_t c_hello[] = { 0x68, 0x04, 0x65, 0x6C, 0x6C, 0x6F,
        0x20, 0x21, 0x05, 0x00, 0x00 };
    static const uint8_t c_far[] = { 0x00, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
        0x06, 0x07, 0x08, 0x00, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F,
        0x10, 0x10, 0x11, 0x12, 0x13, 0x16, 0x70, 0x13, 0x00, 0x00 };
    uint8_t out[256];
    size_t n = 0;

    CHECK(evo_zx7_decompress(out, sizeof out, c_a, sizeof c_a, &n) == 0 && n == 1 && out[0] == 'A');
    CHECK(evo_zx7_decompress(out, sizeof out, c_a6, sizeof c_a6, &n) == 0 && n == 6 &&
          !memcmp(out, "AAAAAA", 6));
    CHECK(evo_zx7_decompress(out, sizeof out, c_hello, sizeof c_hello, &n) == 0 && n == 23 &&
          !memcmp(out, "hello hello hello hello", 23));
    CHECK(evo_zx7_decompress(out, sizeof out, c_far, sizeof c_far, &n) == 0 && n == 200);
    for (int i = 0; i < 200; i++) CHECK(out[i] == (uint8_t)(i % 20));
    CHECK(evo_zx7_decompress(out, 2, c_hello, sizeof c_hello, &n) != 0);
    CHECK(evo_zx7_decompress(out, sizeof out, c_hello, sizeof c_hello - 4, &n) != 0);
    CHECK(evo_zx7_decompress(out, sizeof out, c_a, 0, &n) != 0);
    CHECK(evo_zx7_decompress(NULL, sizeof out, c_a, sizeof c_a, &n) != 0);
    memset(out, 0, sizeof out);
    zx7_Decompress(out, c_hello);
    CHECK(!memcmp(out, "hello hello hello hello", 23));
}

/* A small archive. Replaced files keep their data, as in flash. */
static struct { char name[9]; const unsigned char *data; u32 size; } archive[12];
static unsigned char flash[8192];
static u32 flash_used, flash_writes, flash_limit;

static int archive_index(const char *name)
{
    for (int i = 0; i < 12; i++) if (archive[i].data && !strcmp(archive[i].name, name)) return i;
    return -1;
}
static const void *archive_find(const char *name, u32 *size)
{
    int i = archive_index(name);
    *size = i < 0 ? 0 : archive[i].size;
    return i < 0 ? NULL : archive[i].data;
}
static int archive_delete(const char *name)
{
    int i = archive_index(name);
    if (i < 0) return -1;
    archive[i].data = NULL;
    return 0;
}
static int archive_write(const char *name, const void *data, u32 size)
{
    int i = 0;
    if (!size) return -1;
    if (size > flash_limit - flash_used) return -2;
    archive_delete(name);
    while (archive[i].data) i++;
    strcpy(archive[i].name, name);
    archive[i].data = memcpy(flash + flash_used, data, size);
    archive[i].size = size;
    flash_used += size;
    flash_writes++;
    return 0;
}
static const void *archive_next(u32 *cursor, char *name, u32 *size)
{
    while (*cursor < 12) {
        u32 i = (*cursor)++;
        if (!archive[i].data) continue;
        strcpy(name, archive[i].name);
        *size = archive[i].size;
        return archive[i].data;
    }
    return NULL;
}
static u32 archive_space(void) { return flash_limit - flash_used; }

static int stored(const char *name, const char *text)
{
    u32 size;
    const void *data = archive_find(name, &size);
    return data && size == strlen(text) && !memcmp(data, text, size);
}

static void test_files(void)
{
    static AppAPI api;
    AppAPI *old_api = __evo_crt_state.api;
    char buf[64];
    FILE *f, *g;

    api.file_find = archive_find; api.file_write = archive_write; api.file_delete = archive_delete;
    api.file_next = archive_next; api.file_space = archive_space;
    __evo_crt_state.api = &api;
    flash_limit = 1000;

    /* Writing is stored once, on close. */
    CHECK(!fopen("NOTES", "r") && errno == ENOENT);
    f = fopen("notes", "w");
    CHECK(f && fprintf(f, "%d %s\n", 42, "apples") == 10 && fputs("second\n", f) == 0 && fputc('!', f) == '!');
    CHECK(fgetc(f) == EOF && ferror(f) && errno == EBADF);
    CHECK(!flash_writes && ftell(f) == 18 && fclose(f) == 0 && flash_writes == 1);
    CHECK(stored("NOTES", "42 apples\nsecond\n!"));

    f = fopen("Notes", "rb");
    CHECK(f && fgets(buf, sizeof buf, f) && !strcmp(buf, "42 apples\n"));
    CHECK(fgets(buf, 4, f) && !strcmp(buf, "sec") && ftell(f) == 13);
    CHECK(ungetc('X', f) == 'X' && ftell(f) == 12 && !feof(f) && fgetc(f) == 'X' && fgetc(f) == 'o');
    CHECK(fread(buf, 4, 3, f) == 1 && feof(f) && !ferror(f) && fgetc(f) == EOF);
    CHECK(!fgets(buf, sizeof buf, f));
    CHECK(fseek(f, -1, SEEK_END) == 0 && !feof(f) && fgetc(f) == '!' && !feof(f) && fgetc(f) == EOF && feof(f));
    CHECK(fseek(f, -1, SEEK_SET) == EOF && fseek(f, 100, SEEK_SET) == 0 && fgetc(f) == EOF);
    rewind(f);
    CHECK(fread(buf, 5, 2, f) == 2 && !memcmp(buf, "42 apples\n", 10));
    CHECK(fread(buf, SIZE_MAX / 2, 3, f) == 0 && feof(f));
    CHECK(fwrite("x", 1, 1, f) == 0 && ferror(f) && fclose(f) == 0 && flash_writes == 1);

    /* Update, append, and a gap that is filled with zeros. */
    f = fopen("NOTES", "r+");
    CHECK(f && fgetc(f) == '4' && fseek(f, 0, SEEK_CUR) == 0 && fputc('3', f) == '3' && fclose(f) == 0);
    CHECK(stored("NOTES", "43 apples\nsecond\n!"));
    f = fopen("NOTES", "a+");
    CHECK(f && fgetc(f) == '4' && fputs("end", f) == 0 && ftell(f) == 21 && fclose(f) == 0);
    CHECK(stored("NOTES", "43 apples\nsecond\n!end"));
    f = fopen("GAP", "w+");
    CHECK(f && fseek(f, 3, SEEK_SET) == 0 && fputc('z', f) == 'z' && fseek(f, 0, SEEK_SET) == 0);
    CHECK(fread(buf, 1, 9, f) == 4 && !memcmp(buf, "\0\0\0z", 4) && fclose(f) == 0);

    /* Unchanged files use no archive space, and empty ones are not stored. */
    u32 writes = flash_writes;
    f = fopen("NOTES", "r+");
    CHECK(f && fclose(f) == 0);
    f = fopen("GAP", "w");
    CHECK(f && fwrite("\0\0\0z", 4, 1, f) == 1 && fclose(f) == 0 && writes == flash_writes);
    f = fopen("GAP", "w");
    CHECK(f && archive_index("GAP") >= 0 && fclose(f) == 0 && archive_index("GAP") < 0);

    /* Names, modes and too many files. */
    CHECK(!fopen("A.TXT", "w") && errno == EINVAL && !fopen("9LIVES", "w") && !fopen("NINECHARS", "w") && !fopen("", "w"));
    CHECK(!fopen("NOTES", "q") && errno == EINVAL && !fopen("NOTES", "wx") && errno == EEXIST);
    FILE *all[FOPEN_MAX];
    for (int i = 0; i < FOPEN_MAX; i++) CHECK((all[i] = fopen("NOTES", "r")) != NULL);
    CHECK(!fopen("NOTES", "r") && errno == EMFILE);
    for (int i = 0; i < FOPEN_MAX; i++) CHECK(fclose(all[i]) == 0);

    /* A full archive keeps the old file. The writer can try again. */
    f = fopen("NOTES", "w");
    for (int i = 0; i < 1000; i++) CHECK(fputc('a' + i % 26, f) != EOF);
    CHECK(fflush(f) == EOF && errno == ENOSPC && ferror(f) && stored("NOTES", "43 apples\nsecond\n!end"));
    flash_limit = sizeof flash;
    CHECK(fflush(NULL) == 0 && archive_find("NOTES", &writes) && writes == 1000 && fclose(f) == 0);

    CHECK(rename("NOTES", "OTHER") == 0 && archive_index("NOTES") < 0 && archive_index("OTHER") >= 0);
    CHECK(rename("NOTES", "X") == EOF && errno == ENOENT);
    f = fopen("OTHER", "a");
    CHECK(fputc('+', f) == '+' && rename("OTHER", "MOVED") == 0 && archive_index("OTHER") < 0 && fclose(f) == 0);
    CHECK(archive_find("MOVED", &writes) && writes == 1001 && rename("MOVED", "OTHER") == 0);
    f = fopen("OTHER", "r"); g = freopen("NOTHING", "r", f);
    CHECK(f && !g && (f = fopen("OTHER", "r")) != NULL && freopen("FRESH", "w", f) == f && fclose(f) == 0);
    CHECK(remove("other") == 0 && remove("OTHER") == EOF);

    /* exit() stores what is still open. A reader keeps the old contents. */
    f = fopen("LATE", "w");
    fputs("one", f); fflush(f);
    g = fopen("LATE", "r");
    fputs("two", f);
    __evo_store_files();
    CHECK(stored("LATE", "onetwo") && fread(buf, 1, 9, g) == 3 && fclose(f) == 0 && fclose(g) == 0);

    /* fileioc. */
    uint8_t h = ti_Open("Save", "w");
    int numbers[3] = { 1, 2, 3 }, back[3] = { 0 };
    CHECK(h && ti_Write(numbers, sizeof *numbers, 3, h) == 3 && ti_Tell(h) == 12 && ti_GetSize(h) == 12);
    CHECK(ti_Rewind(h) == 0 && ti_Read(back, sizeof *back, 3, h) == 3 && !memcmp(back, numbers, 12));
    CHECK(ti_Seek(4, SEEK_SET, h) == 0 && ti_Seek(9, SEEK_CUR, h) == EOF && ti_Tell(h) == 4 && !ti_IsArchived(h));
    CHECK(ti_SetArchiveStatus(true, h) && archive_index("SAVE") >= 0);
    int two = 22;
    memcpy(ti_GetDataPtr(h), &two, sizeof two);
    CHECK(ti_Close(h) && !ti_Close(h) && !ti_Close(0) && !ti_Close(200));
    h = ti_Open("SAVE", "r");
    CHECK(h && ti_IsArchived(h) && ti_GetDataPtr(h) == archive_find("SAVE", &writes));
    CHECK(ti_Seek(4, SEEK_SET, h) == 0 && ti_Read(back, 4, 1, h) == 1 && back[0] == 22 && ti_PutC('x', h) == EOF);
    ti_GetName(buf, h);
    CHECK(!strcmp(buf, "SAVE") && ti_Resize(4, h) == 0 && ti_Close(h));
    h = ti_Open("SAVE", "a");
    CHECK(h && ti_Resize(20, h) == 20 && ti_GetSize(h) == 20 && ti_Resize(4, h) == 4 && ti_PutC('k', h) == 'k' && ti_Close(h));
    CHECK(archive_find("SAVE", &writes) && writes == 5);
    CHECK(ti_Rename("SAVE", "late") == 1 && ti_Rename("SAVE", "PACK1") == 0 && ti_Rename("SAVE", "Z") == 2);
    CHECK(!ti_OpenVar("PACK1", "r", 5) && ti_ArchiveHasRoom(10) && !ti_ArchiveHasRoom(sizeof flash));

    void *at = NULL;
    archive_write("PACK2", "LVLS two", 8); archive_write("PACK3", "LVL", 3); archive_write("PACK4", "LVLS", 4);
    CHECK(!strcmp(ti_Detect(&at, "LVLS"), "PACK2") && !strcmp(ti_Detect(&at, "LVLS"), "PACK4") && !ti_Detect(&at, "LVLS"));
    int count = 0;
    for (at = NULL; ti_Detect(&at, NULL); count++) { }
    CHECK(count == 5 && ti_Delete("PACK1") && !ti_Delete("PACK1"));
    ti_Open("PACK2", "r+");
    ti_CloseAll();
    CHECK(!ti_Close(1));
    __evo_crt_state.api = old_api;
}

static void test_numbers_from_text(void)
{
    static const struct { const char *text; double value; int used; } cases[] = {
        { "0", 0, 1 }, { " -12.5e1x", -125, 8 }, { "1e", 1, 1 }, { "1e+", 1, 1 }, { ".5", .5, 2 },
        { "5.", 5, 2 }, { ".", 0, 0 }, { "-", 0, 0 }, { "+.e3", 0, 0 }, { "0.1", 0.1, 3 },
        { "123456789012345678", 123456789012345678., 18 }, { "1e22", 1e22, 4 },
        { "0.000001", 0.000001, 8 }, { "3.14159265358979", 3.14159265358979, 16 },
        { "1000000000000000000000000000000", 1e30, 31 }, { "0x10", 0, 1 }, { "1.2.3", 1.2, 3 },
    };
    char *end;
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
        double v = strtod(cases[i].text, &end), error = v - cases[i].value;
        if (error < 0) error = -error;
        CHECK(end - cases[i].text == cases[i].used);
        CHECK(error <= (cases[i].value < 0 ? -cases[i].value : cases[i].value) * 4e-16);
    }
    errno = 0;
    CHECK(__builtin_isinf(strtod("1e999", NULL)) && errno == ERANGE);
    errno = 0;
    CHECK(strtod("-1e-999", NULL) == 0 && errno == ERANGE && strtod("0e999", NULL) == 0);
    CHECK(__builtin_isinf(strtod("-Infinity!", &end)) && *end == '!' && __builtin_isnan(strtod("nan", NULL)));
    errno = 0;
    CHECK(strtof("1e39", NULL) > 1e38f && errno == ERANGE && strtof("0.1", NULL) == 0.1f && atof("2.5") == 2.5);

    int a = 0, b = 0, c = 0;
    char word[8], set[8], two[2];
    short s = 0; long long big = 0; double d = 0; float f = 0; unsigned u = 0; signed char tiny = 0;
    CHECK(sscanf("12 -7,0x1F", "%d%d,%i", &a, &b, &c) == 3 && a == 12 && b == -7 && c == 31);
    CHECK(sscanf("  apples: 4.5e1 2.25", "%7s %lf%f", word, &d, &f) == 3 && !strcmp(word, "apples:") && d == 45 && f == 2.25f);
    CHECK(sscanf("abc123", "%[a-c]%2c%n", set, two, &a) == 2 && !strcmp(set, "abc") && two[0] == '1' && two[1] == '2' && a == 5);
    CHECK(sscanf("x]y", "%[^]]%*c%c", set, two) == 2 && !strcmp(set, "x") && two[0] == 'y');
    CHECK(sscanf("12345", "%2d%*1d%hd", &a, &s) == 2 && a == 12 && s == 45);
    CHECK(sscanf("-9000000000 017 ff 300", "%lld %i %x %hhd", &big, &a, &u, &tiny) == 4 &&
          big == -9000000000LL && a == 15 && u == 255 && tiny == 44);
    CHECK(sscanf("50%", "%d%%", &a) == 1 && a == 50 && sscanf("x", "%d", &a) == 0);
    CHECK(sscanf("", "%d", &a) == EOF && sscanf("7", "%d %d", &a, &b) == 1 && sscanf("7", "8") == 0);
}

static void test_dates(void)
{
    char text[128];
    /* 2024-02-29 13:05:09, a Thursday */
    time_t t = 1709211909;
    struct tm tm = *gmtime(&t);
    CHECK(tm.tm_year == 124 && tm.tm_mon == 1 && tm.tm_mday == 29 && tm.tm_wday == 4 && tm.tm_yday == 59);
    CHECK(tm.tm_hour == 13 && tm.tm_min == 5 && tm.tm_sec == 9 && mktime(&tm) == t);
    CHECK(strftime(text, sizeof text, "%a %A %b %B %d %e %H %I %j %p %y %u|%F %T|%D %R%%", &tm) &&
          !strcmp(text, "Thu Thursday Feb February 29 29 13 01 060 PM 24 4|2024-02-29 13:05:09|02/29/24 13:05%"));
    CHECK(!strcmp(asctime(&tm), "Thu Feb 29 13:05:09 2024\n"));
    CHECK(strftime(text, 11, "%F", &tm) == 10 && strftime(text, 10, "%F", &tm) == 0);
    /* Every day for 136 years, forward and back. */
    for (uint32_t day = 0; day < 49000; day++) {
        time_t start = day * 86400UL;
        tm = *gmtime(&start);
        CHECK(mktime(&tm) == start && tm.tm_wday == (int)((day + 4) % 7));
    }
    tm = (struct tm){ .tm_year = 123, .tm_mon = 13, .tm_mday = 30, .tm_sec = -1 };
    CHECK(mktime(&tm) != (time_t)-1 && tm.tm_mon == 1 && tm.tm_mday == 29 && tm.tm_hour == 23 && tm.tm_sec == 59);
    tm = (struct tm){ .tm_year = 60, .tm_mday = 1 };
    CHECK(mktime(&tm) == (time_t)-1);
}

static unsigned shows, waited;
static void count_show(void) { shows++; }
static void count_wait(u32 ms) { waited += ms; }
static u16 next_key;
static u16 give_key(void) { u16 k = next_key; next_key = 0; return k; }

static void test_ce_functions(void)
{
    static AppAPI api;
    AppAPI *old_api = __evo_crt_state.api;
    api.delay_ms = count_wait; api.poll_key = give_key; api.wait_key = give_key;
    __evo_crt_state.api = &api;
    __evo_show_screen = count_show;
    delay(5); msleep(6); sleep(2); usleep(1500); ticksleep(1);
    CHECK(waited == 5 + 6 + 2000 + 2 + 1 && shows == 6);
    next_key = K_ENTER;
    CHECK(os_GetCSC() == sk_Enter && os_GetCSC() == 0);
    next_key = K_ADD; CHECK(os_GetCSC() == sk_Add);
    next_key = K_POW; CHECK(os_GetCSC() == sk_Power);
    next_key = K_TOGGLE; CHECK(os_GetCSC() == sk_Recip);
    next_key = K_D7;
    CHECK(os_GetKey() == k_7);
    next_key = K_ALPHA;
    CHECK(os_GetKey() == 0xFF);
    srandom(0);
    for (int i = 0; i < 1000; i++) { int r = (int)randInt(3, 6); CHECK(r >= 3 && r <= 6); }
    __evo_show_screen = NULL;
    __evo_crt_state.api = old_api;
}

static int lit(int x, int y, int color) { return drawn[y * 320 + x] == color; }
static int count_lit(int color)
{
    int n = 0;
    for (int i = 0; i < 320 * 240; i++) n += drawn[i] == color;
    return n;
}
static int shown(int x, int y, int color) { return pixels[y * 320 + x] == expected_color((uint8_t)color); }
static int font_bits(char c)
{
    int n = 0;
    for (int i = 0; i < 8; i++) n += __builtin_popcount(__evo_font[c - 32][i]);
    return n;
}

static void test_graphx_more(void)
{
    static AppAPI api;
    static const uint8_t arrow_data[2 + 9] = { 3, 3, 1, 2, 3, 0, 5, 0, 7, 0, 0 };
    const gfx_sprite_t *arrow = (const gfx_sprite_t *)arrow_data;
    gfx_TempSprite(out, 6, 6);
    gfx_UninitedRLETSprite(rle, 32);
    AppAPI *old_api = __evo_crt_state.api;

    api.fb = pixels; api.present = count_show; api.api_version = 3;
    api.ticks = gfx_ticks; api.delay_ms = gfx_delay; api.clear = clear_pixels;
    __evo_crt_state.api = &api;
    gfx_Begin();

    /* What was drawn to the screen is shown once, and the buffer only on a swap. */
    shows = 0;
    gfx_FillScreen(7);
    CHECK(shows == 0);
    __evo_show_screen(); __evo_show_screen();
    CHECK(shows == 1 && shown(0, 0, 7) && shown(319, 239, 7));
    gfx_SetDrawBuffer();
    gfx_FillScreen(9);
    __evo_show_screen();
    CHECK(shows == 1 && shown(5, 5, 7));
    gfx_SwapDraw();
    CHECK(shows == 2 && shown(5, 5, 9) && gfx_GetPixel(5, 5) == 7);
    gfx_SetDrawScreen();
    CHECK(gfx_GetPixel(5, 5) == 9);

    /* A new palette applies to what is on the screen. */
    gfx_palette[9] = gfx_RGBTo1555(255, 0, 0);
    __evo_show_screen();
    CHECK(shows == 3 && pixels[0] == 0xF800);
    gfx_SetDefaultPalette(gfx_8bpp);

    /* Blits copy between the two and show the rows. */
    gfx_SetColor(20);
    gfx_FillRectangle(10, 10, 4, 4);
    __evo_show_screen();
    gfx_BlitRectangle(gfx_screen, 10, 10, 2, 2);
    gfx_SetDrawBuffer();
    CHECK(gfx_GetPixel(11, 11) == 20 && gfx_GetPixel(12, 11) == 7);
    gfx_BlitLines(gfx_buffer, 100, 2);
    CHECK(shown(0, 99, 9) && shown(0, 100, 7) && shown(319, 101, 7) && shown(0, 102, 9));
    gfx_CopyRectangle(gfx_buffer, gfx_screen, 10, 10, 200, 200, 2, 2);
    CHECK(shown(200, 200, 20) && shown(201, 201, 20) && shown(202, 200, 9));

    /* Writes through pointers appear as well. */
    gfx_vbuffer[3][4] = 30;
    CHECK(gfx_GetPixel(4, 3) == 30 && sizeof gfx_vbuffer == 76800);
    gfx_SetDrawScreen();
    gfx_vbuffer[3][5] = 31;
    __evo_show_screen();
    CHECK(shown(5, 3, 31) && !shown(4, 3, 30));
    uint8_t *vram = gfx_vram;
    CHECK(vram[3 * 320 + 5] + vram[76800 + 3 * 320 + 5] == 31 + 7);

    /* 60 swaps take a second, however fast the program is, and none is delayed after a pause. */
    gfx_time += 1000;
    gfx_SwapDraw();
    u32 started = gfx_time;
    for (int i = 0; i < 60; i++) gfx_SwapDraw();
    CHECK(gfx_time - started >= 990 && gfx_time - started <= 1010);
    gfx_time += 500; gfx_waited = 0;
    gfx_SwapDraw();
    CHECK(gfx_waited == 0);

    /* A program that only draws is shown from time to time. */
    gfx_Begin();
    gfx_time += 100; shows = 0;
    for (int i = 0; i < 200; i++) gfx_SetPixel(1, 1);
    CHECK(shows == 1);
    gfx_SetDrawBuffer();
    gfx_FillScreen(0);
    shows = 2;

    /* Rotation in quarters, both ways of doing it. */
    static const uint8_t clockwise[9] = { 7, 0, 1, 0, 5, 2, 0, 0, 3 };
    gfx_SetTransparentColor(0);
    CHECK(gfx_RotateSpriteC(arrow, out) == out && !memcmp(out->data, clockwise, 9));
    gfx_UninitedSprite(back, 6, 6);
    gfx_RotateSpriteCC(out, back);
    CHECK(!memcmp(back, arrow_data, sizeof arrow_data));
    gfx_RotateSpriteHalf(arrow, out);
    CHECK(out->data[8] == 1 && out->data[2] == 7);
    gfx_RotateSprite(arrow, out, 0);
    CHECK(!memcmp(out, arrow_data, sizeof arrow_data));
    CHECK(gfx_RotateScaleSprite(arrow, out, 0, 128)->width == 6 && out->data[0] == 1 && out->data[1] == 1 &&
          out->data[7] == 1 && out->data[5] == 3);
    out->width = 6; out->height = 3;
    gfx_ScaleSprite(arrow, out);
    CHECK(out->data[0] == 1 && out->data[1] == 1 && out->data[5] == 3 && out->data[8] == 5);

    /* Drawing a rotated sprite does the same as rotating and then drawing it. */
    static uint8_t big_data[2 + 256], turned_data[2 + 33 * 33];
    static uint8_t expected[320 * 240];
    gfx_sprite_t *big = (gfx_sprite_t *)big_data, *turned = (gfx_sprite_t *)turned_data;
    big->width = big->height = 16;
    for (int i = 0; i < 256; i++) big->data[i] = (uint8_t)(1 + i % 250);
    for (int angle = 0; angle < 256; angle += 7) {
        gfx_FillScreen(0);
        gfx_TransparentSprite(gfx_RotateScaleSprite(big, turned, (uint8_t)angle, 100), 300, -5);
        memcpy(expected, drawn, sizeof expected);
        gfx_FillScreen(0);
        CHECK(gfx_RotatedScaledTransparentSprite(big, 300, -5, (uint8_t)angle, 100) == 25);
        CHECK(!memcmp(expected, drawn, sizeof expected) && count_lit(0) < 320 * 240);
    }

    /* Run lengths: a row is transparent, opaque, transparent... */
    static const uint8_t runs[] = { 3, 3, 0, 3, 1, 2, 3, 1, 1, 5, 1, 0, 1, 7, 2 };
    gfx_ConvertToRLETSprite(arrow, rle);
    CHECK(!memcmp(rle, runs, sizeof runs));
    gfx_rletsprite_t *made = gfx_ConvertMallocRLETSprite(arrow);
    CHECK(made && !memcmp(made, runs, sizeof runs));
    free(made);
    memset(out, 0xEE, 11);
    gfx_ConvertFromRLETSprite(rle, out);
    CHECK(!memcmp(out, arrow_data, sizeof arrow_data));
    gfx_FillScreen(9);
    gfx_RLETSprite(rle, -1, 238);
    CHECK(lit(0, 238, 2) && lit(1, 238, 3) && lit(0, 239, 5) && lit(1, 239, 9) && count_lit(9) == 320 * 240 - 3);
    gfx_RLETSprite(rle, INT_MAX, INT_MIN);
    gfx_RLETSprite(rle, INT_MIN, 0);
    CHECK(count_lit(9) == 320 * 240 - 3);

    /* Shapes. */
    gfx_FillScreen(0);
    gfx_SetColor(6);
    gfx_FillEllipse(100, 100, 20, 10);
    int area_of_ellipse = count_lit(6);
    CHECK(area_of_ellipse > 590 && area_of_ellipse < 680 && lit(80, 100, 6) && lit(120, 100, 6) &&
          lit(100, 90, 6) && lit(100, 110, 6) && !lit(79, 100, 6) && !lit(100, 89, 6));
    gfx_FillScreen(0);
    gfx_Ellipse(100, 100, 20, 10);
    CHECK(lit(80, 100, 6) && lit(100, 90, 6) && lit(100, 110, 6) && lit(120, 100, 6) && !lit(100, 100, 6));
    /* Closed: a fill from inside stays inside. */
    gfx_FloodFill(100, 100, 7);
    CHECK(lit(100, 100, 7) && !lit(0, 0, 7) && count_lit(6) + count_lit(7) == area_of_ellipse);
    gfx_FillScreen(0);
    static const int triangle[6] = { 10, 10, 50, 10, 10, 50 };
    gfx_Polygon(triangle, 3);
    CHECK(lit(30, 10, 6) && lit(10, 30, 6) && lit(30, 30, 6) && !lit(20, 20, 6));
    gfx_SetClipRegion(5, 5, 60, 60);
    gfx_FloodFill(55, 55, 8);
    CHECK(lit(5, 5, 8) && lit(59, 59, 8) && !lit(4, 5, 8) && !lit(60, 59, 8) && lit(20, 20, 0));
    gfx_FloodFill(200, 200, 8);
    CHECK(lit(200, 200, 0));

    /* Shifts stay in the clip region. */
    gfx_SetClipRegion(0, 0, 320, 240);
    gfx_FillScreen(0);
    gfx_SetClipRegion(10, 10, 20, 20);
    gfx_SetColor(5); gfx_SetPixel(12, 12);
    gfx_ShiftRight(3); CHECK(lit(15, 12, 5));
    gfx_ShiftDown(4); CHECK(lit(15, 16, 5));
    gfx_ShiftLeft(5); CHECK(lit(10, 16, 5));
    gfx_ShiftUp(6); CHECK(lit(10, 10, 5));
    gfx_ShiftUp(200);
    gfx_SetClipRegion(0, 0, 320, 240);
    CHECK(lit(9, 16, 0) && lit(20, 12, 0));
    gfx_FillScreen(0);
    gfx_SetPixel(1, 1); gfx_SetPixel(4, 4);
    gfx_CopyRectangle(gfx_buffer, gfx_buffer, 0, 0, 2, 2, 6, 6);
    CHECK(lit(3, 3, 5) && lit(6, 6, 5) && lit(1, 1, 5) && lit(4, 4, 0));

    CHECK(gfx_Darken(0xFFFF, 0) == 0 && gfx_Darken(0x7FFF, 255) == 0x7FFF - 0x8000 + 0x8000 && gfx_Lighten(0, 0) == 0xFFFF);
    CHECK(gfx_Darken(gfx_RGBTo1555(248, 0, 0), 128) == 16 << 10);

    /* Built-in text, with its background, and then custom characters. */
    static const uint8_t dot[8] = { 0x80, 0, 0, 0, 0, 0, 0, 0xC0 };
    gfx_FillScreen(0);
    gfx_SetTextFGColor(3); gfx_SetTextBGColor(4); gfx_SetTextTransparentColor(255);
    gfx_PrintStringXY("ab", 10, 20);
    int width = __evo_font_widths['a' - 32] + __evo_font_widths['b' - 32];
    CHECK(count_lit(3) == font_bits('a') + font_bits('b') && gfx_GetTextX() == 10 + width);
    CHECK(count_lit(3) + count_lit(4) == 8 * width && gfx_GetStringWidth("ab") == (unsigned)width);
    int ink = 0;
    for (int i = 0; i < 64; i++) ink += gfx_GetSpriteChar('a')->data[i] == 3;
    CHECK(ink == font_bits('a') && gfx_GetSpriteChar('a')->width == 8);
    gfx_SetTextScale(1, 2);
    gfx_PrintStringXY("a", 100, 100);
    CHECK(count_lit(3) == 3 * font_bits('a') + font_bits('b') && lit(100, 115, 4) && lit(100, 116, 0));
    gfx_SetTextScale(1, 1);
    gfx_SetTextBGColor(255);
    uint8_t *after = gfx_SetCharData('b', dot);
    CHECK(after && after == gfx_SetCharData('c', NULL) && gfx_SetCharData('b', NULL)[7] == 0xC0);
    gfx_FillScreen(0);
    gfx_PrintStringXY("b", 50, 50);
    CHECK(count_lit(3) == 3 && lit(50, 50, 3) && lit(51, 57, 3));
    gfx_PrintStringXY("a", 60, 50);
    CHECK(count_lit(3) == 3 + font_bits('a'));
    gfx_SetFontData(NULL);
    gfx_SetMonospaceFont(8);
    CHECK(gfx_GetStringWidth("abc") == 24);
    gfx_SetTextConfig(gfx_text_clip);
    gfx_SetClipRegion(0, 0, 53, 240);
    gfx_FillScreen(0);
    gfx_PrintStringXY("a", 50, 50);
    CHECK(count_lit(3) > 0 && count_lit(3) < font_bits('a') && lit(53, 53, 0));

    /* A font with two characters, 'A' (10 wide) and 'B' (3 wide), 2 pixels high. */
    static const uint8_t font[] = {
        0, 2, 2, 'A', 18, 0, 0, 20, 0, 0, 0, 1, 1, 0x80, 0, 0, 0, 2,
        10, 3,                              /* widths */
        24 - 1, 0, 28 - 2, 0,               /* bitmaps, from their third byte */
        0x40, 0x80, 0xC0, 0xFF,             /* A: x.......  .x / xxxxxxxx xx */
        0xA0, 0x40                          /* B: x.x / .x. */
    };
    static const uint8_t pack_start[] = { 'F', 'O', 'N', 'T', 'P', 'A', 'C', 'K', 0, 0, 0, 1, 15, 0, 0 };
    static uint8_t pack[sizeof pack_start + sizeof font];
    memcpy(pack, pack_start, sizeof pack_start);
    memcpy(pack + sizeof pack_start, font, sizeof font);
    CHECK(!fontlib_LoadFont((const fontlib_font_t *)(font + 1), 0));
    CHECK(fontlib_GetFontByIndexRaw((const fontlib_font_pack_t *)pack, 1) == NULL);
    fontlib_font_t *found = fontlib_GetFontByStyleRaw((const fontlib_font_pack_t *)pack, 1, 9, 0x80, 0x80, 0, FONTLIB_ITALIC);
    CHECK((uint8_t *)found == pack + 15 && fontlib_LoadFont(found, 0));
    gfx_SetClipRegion(0, 0, 320, 240);
    gfx_FillScreen(0);
    CHECK(fontlib_GetStringWidth("AB\nA") == 13 && *fontlib_GetLastCharacterRead() == '\n' && fontlib_GetCurrentFontHeight() == 4);
    fontlib_SetWindow(10, 10, 14, 8);
    fontlib_HomeUp();
    fontlib_SetColors(3, 4);
    CHECK(fontlib_DrawString("A") == 20 && lit(10, 11, 3) && lit(11, 11, 4) && lit(19, 11, 3) && lit(19, 12, 3) &&
          lit(10, 10, 4) && lit(10, 13, 4) && count_lit(3) == 12);
    /* 'B' fits, the next 'A' wraps, and the window is then full. */
    CHECK(fontlib_DrawString("BAxB") == 20 && *fontlib_GetLastCharacterRead() == 'x' && lit(20, 11, 3) &&
          lit(21, 12, 3) && lit(10, 15, 3) && fontlib_GetCursorY() == 14);
    CHECK(fontlib_Newline());
    fontlib_SetNewlineOptions(FONTLIB_AUTO_SCROLL);
    fontlib_SetCursorPosition(10, 14);
    CHECK(!fontlib_Newline() && fontlib_GetCursorY() == 14 && lit(10, 11, 3) && lit(20, 11, 4) + lit(20, 11, 0) == 1);

    gfx_SetDrawScreen();
    gfx_FillScreen(1);
    gfx_End();
    CHECK(shows == 4 && pixels[0] == 0xFFFF);
    __evo_show_screen = NULL;
    __evo_crt_state.api = old_api;
}

static void test_more_compression(void)
{
    static const uint8_t zx0[] = {
        104, 104, 101, 108, 224, 111, 32, 244, 33, 19, 44, 32, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
        10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30,
        31, 32, 33, 34, 35, 36, 37, 38, 39, 133, 176, 110, 65, 254, 17, 18, 178, 0, 84, 37,
        1, 210, 6, 8, 10, 12, 15, 18, 21, 24, 28, 32, 36, 40, 45, 50, 55, 60, 66, 72, 78,
        84, 91, 98, 105, 112, 120, 128, 136, 144, 153, 162, 171, 180, 190, 200, 210, 220,
        231, 242, 253, 8, 20, 32, 44, 56, 69, 82, 95, 108, 122, 136, 150, 164, 179, 194,
        209, 224, 240, 0, 16, 32, 49, 66, 83, 100, 118, 136, 154, 172, 191, 210, 229, 248,
        12, 32, 52, 72, 93, 114, 135, 156, 178, 200, 222, 244, 11, 34, 57, 80, 104, 128,
        152, 176, 201, 226, 251, 20, 46, 72, 98, 124, 151, 178, 205, 232, 4, 32, 60, 88,
        117, 146, 175, 204, 234, 254, 77, 85, 86
    };
    static const uint8_t lz4[] = {
        193, 0, 0, 109, 104, 101, 108, 108, 111, 32, 6, 0, 255, 27, 44, 32, 0, 1, 2, 3, 4,
        5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
        27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 0, 21, 31, 65, 1, 0, 255,
        25, 33, 0, 0, 86, 1, 240, 109, 6, 8, 10, 12, 15, 18, 21, 24, 28, 32, 36, 40, 45, 50,
        55, 60, 66, 72, 78, 84, 91, 98, 105, 112, 120, 128, 136, 144, 153, 162, 171, 180,
        190, 200, 210, 220, 231, 242, 253, 8, 20, 32, 44, 56, 69, 82, 95, 108, 122, 136,
        150, 164, 179, 194, 209, 224, 240, 0, 16, 32, 49, 66, 83, 100, 118, 136, 154, 172,
        191, 210, 229, 248, 12, 32, 52, 72, 93, 114, 135, 156, 178, 200, 222, 244, 11, 34,
        57, 80, 104, 128, 152, 176, 201, 226, 251, 20, 46, 72, 98, 124, 151, 178, 205, 232,
        4, 32, 60, 88, 117, 146, 175, 204, 234, 104, 101, 108, 108, 111, 32, 104, 101, 108,
        108, 111
    };
    static uint8_t want[536], got[540];
    size_t n = 0;
    memcpy(want, "hello hello hello hello, ", 25); n = 25;
    for (int i = 0; i < 80; i++) want[n++] = (uint8_t)(i % 40);
    memset(want + n, 'A', 300); n += 300;
    for (unsigned i = 0; i < 120; i++) want[n++] = (uint8_t)(i * i >> 3);
    memcpy(want + n, "hello hello", 11);

    memset(got, 0xEE, sizeof got);
    zx0_Decompress(got, zx0);
    CHECK(!memcmp(got, want, 536) && got[536] == 0xEE);
    memset(got, 0xEE, sizeof got);
    CHECK(lz4_Decompress_Block(got, lz4 + 3, sizeof lz4 - 3) == 536 && !memcmp(got, want, 536) && got[536] == 0xEE);
    memset(got, 0xEE, sizeof got);
    lz4_Decompress(got, lz4);
    CHECK(!memcmp(got, want, 536) && got[536] == 0xEE);
}

double host_math(int function, double x, double y);

/* Every function against the host's, over all kinds of numbers. */
static void test_math_accuracy(void)
{
    static double (*const one[])(double) = {
        sqrt, cbrt, exp, exp2, expm1, log, log2, log10, log1p, sin, cos, tan, asin, acos,
        atan, sinh, cosh, tanh, asinh, acosh, atanh, erf, erfc, tgamma, lgamma, rint, round,
        floor, ceil, trunc
    };
    static double (*const two[])(double, double) = {
        pow, atan2, hypot, fmod, remainder, nextafter, fdim
    };
    static const double special[] = {
        0, -0.0, 1, -1, 0.5, -0.5, 2, 3, -3, 1.5, -2.5, 10, 1e22, 1e308, -1e308, 5e-324, 2e-308,
        __builtin_inf(), -__builtin_inf(), __builtin_nan("")
    };
    enum { ONE = sizeof one / sizeof *one, TWO = sizeof two / sizeof *two, SPECIAL = sizeof special / sizeof *special };
    uint32_t state = 1;
    for (int f = 0; f < ONE + TWO + 1; f++)
        for (int i = 0; i < 20000; i++) {
            double v[2];
            for (int k = 0; k < 2; k++) {
                state = state * 1664525 + 1013904223;
                double r = state / 4294967296.0 - 0.5;
                static const double scale[] = { 2, 20, 200, 1400, 1e-5, 1e5 };
                v[k] = r * scale[(state >> 8) % 6];
                if (state >> 5 & 1) v[k] = rint(v[k]);
                if (i < SPECIAL * SPECIAL) v[k] = special[k ? i / SPECIAL : i % SPECIAL];
            }
            double x = v[0], y = v[1], want = host_math(f, x, y);
            double got = f < ONE ? one[f](x) : f < ONE + TWO ? two[f - ONE](x, y) : fma(x, y, -x * y);
            double allowed = fabs(want) * 2e-15;
            if (f == ONE || (f < ONE && (one[f] == tgamma || one[f] == erfc))) allowed = fabs(want) * 1e-12;
            if (f < ONE && one[f] == lgamma) allowed += 1e-14 * (1 + fabs(x));
            int same = fabs(got - want) <= allowed;
            if (isnan(want)) same = isnan(got);
            else if (isinf(want)) same = got == want || fabs(got) > 1e307;
            else if (fabs(want) < 1e-300) same = fabs(got) < 1e-299 && (want || got || signbit(want) == signbit(got));
            if (f < ONE && (one[f] == sin || one[f] == cos || one[f] == tan) && isfinite(x) && fabs(x) > 1e6) continue;
            if (same) continue;
            char text[160];
            host_snprintf(text, sizeof text, "function %d of %.17g, %.17g: %.17g, not %.17g", f, x, y, got, want);
            host_log(text);
            CHECK(same);
        }
    int q;
    double whole;
    CHECK(remquo(-29, 10, &q) == 1 && q == -3 && modf(-3.25, &whole) == -0.25 && whole == -3);
    CHECK(frexp(-0x1p-1070, &q) == -0.5 && q == -1069 && ldexp(0.75, -1070) == 0x1.8p-1071 && ilogb(1e300) == 996);
    CHECK(lrint(2.5) == 2 && lrint(3.5) == 4 && llround(-2.5) == -3 && nextafterf(1, 2) == 1 + 0x1p-23f);
    CHECK(sinpi(1) == 0 && cospi(0.5) == 0 && hypotf(3, 4) == 5 && cbrtf(27) == 3 && log10(1e15) == 15);
    CHECK(isless(1.0, 2.0) && !isless(1.0, NAN) && isunordered(1.0, NAN) && issubnormal(1e-310) && !issubnormal(0.0));
}

int evo_test_main(void);
int evo_test_main(void)
{
    test_mem();
    test_str();
    test_ctype();
    test_convert();
    test_sort();
    test_malloc();
    test_printf();
    test_extended_string();
    test_extended_stdlib();
    test_bit_helpers();
    test_console();
    test_files();
    test_keys();
    test_blit8();
    test_keypadc();
    test_graphx();
    test_math_time();
    test_math_accuracy();
    test_compression();
    test_more_compression();
    test_numbers_from_text();
    test_dates();
    test_ce_functions();
    test_graphx_more();
    host_log("host libc tests passed");
    return 0;
}
