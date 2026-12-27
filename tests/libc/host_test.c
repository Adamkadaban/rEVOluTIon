/* Host tests for api/libc. Compiled against the Evo headers; every libc symbol
 * is then prefixed with objcopy so that it cannot collide with the host's. */
#include <alloca.h>
#include <byteswap.h>
#include <ctype.h>
#include <errno.h>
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
    api.poll_key = fake_power_off;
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

static unsigned char gfx_text_buf[64];
static int gfx_text_calls, gfx_text_color, gfx_text_scale, gfx_present_calls;
static void gfx_draw_text(int x, int y, const char *s, u16 color, int scale)
{
    (void)x; (void)y;
    gfx_text_calls++; gfx_text_color = color; gfx_text_scale = scale;
    strncpy((char *)gfx_text_buf, s, sizeof gfx_text_buf - 1);
    gfx_text_buf[sizeof gfx_text_buf - 1] = 0;
}
static void gfx_present(void) { gfx_present_calls++; }
static unsigned gfx_text_width(const char *s, int scale)
{
    return (unsigned)strlen(s) * 8u * (unsigned)scale;
}

static u16 expected_color(uint8_t idx)
{
    uint16_t p = gfx_palette[idx];
    return (u16)(((p & 0x7FE0u) << 1) | ((p >> 15) << 5) | (p & 0x1Fu));
}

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
    api.draw_text = gfx_draw_text;
    api.text_width = gfx_text_width;
    api.api_version = 5;
    __evo_crt_state.api = &api;
    memset(pixels, 0, sizeof pixels);

    gfx_Begin();
    CHECK(gfx_palette[0] == 0x0000 && gfx_palette[1] == 0x0081);
    CHECK(gfx_palette[15] == 0x078F && gfx_palette[255] == 0xFFFF);
    CHECK(gfx_RGBTo1555(255, 255, 255) == 0x7FFF);
    gfx_SetColor(5);
    gfx_FillScreen(5);
    CHECK(pixels[0] == expected_color(5) && pixels[320 * 240 - 1] == expected_color(5));
    CHECK(gfx_GetPixel(0, 0) == 5 && gfx_GetPixel(319, 239) == 5);

    gfx_SetColor(9);
    gfx_FillScreen(5);
    gfx_FillRectangle(2, 3, 4, 5);
    CHECK(pixels[3 * 320 + 2] == expected_color(9));
    CHECK(pixels[7 * 320 + 5] == expected_color(9));
    CHECK(pixels[8 * 320 + 2] == expected_color(5));
    CHECK(pixels[3 * 320 + 6] == expected_color(5));

    /* Sprites, transparency, clipping, flip, and pixel reads. */
    gfx_FillScreen(9);
    gfx_SetTransparentColor(2);
    gfx_TransparentSprite(spr, 1, 1);
    CHECK(pixels[1 * 320 + 1] == expected_color(1));
    CHECK(pixels[1 * 320 + 2] == expected_color(9)); /* index 2 transparent */
    CHECK(pixels[2 * 320 + 1] == expected_color(3));
    CHECK(pixels[2 * 320 + 2] == expected_color(4));
    gfx_SetTransparentColor(1);
    gfx_Sprite(spr, 319, 239); /* clips to a single pixel */
    CHECK(pixels[239 * 320 + 319] == expected_color(1));

    gfx_SetTransparentColor(255);
    gfx_FillScreen(0);
    gfx_SetColor(4);
    gfx_SetClipRegion(2, 2, 5, 5);
    gfx_FillRectangle(0, 0, 10, 10);
    CHECK(pixels[1 * 320 + 1] == expected_color(0));
    CHECK(pixels[2 * 320 + 2] == expected_color(4));
    CHECK(pixels[4 * 320 + 4] == expected_color(4));
    CHECK(pixels[5 * 320 + 5] == expected_color(0));
    { gfx_region_t r = { 0, 0, 100, 100 };
      CHECK(gfx_GetClipRegion(&r) && r.xmin == 2 && r.ymin == 2 &&
            r.xmax == 5 && r.ymax == 5); }
    { gfx_region_t r = { 10, 10, 20, 20 }; CHECK(!gfx_GetClipRegion(&r)); }

    gfx_SetClipRegion(0, 0, GFX_LCD_WIDTH, GFX_LCD_HEIGHT);
    gfx_FillScreen(0);
    gfx_SetColor(6);
    gfx_HorizLine(1, 1, 3);
    gfx_VertLine(5, 1, 3);
    CHECK(pixels[1 * 320 + 1] == expected_color(6) &&
          pixels[1 * 320 + 4] == expected_color(0) &&
          pixels[3 * 320 + 5] == expected_color(6));
    gfx_Line(0, 0, 5, 5);
    CHECK(pixels[5 * 320 + 5] == expected_color(6));
    gfx_Circle(10, 10, 3);
    CHECK(pixels[7 * 320 + 10] == expected_color(6));
    gfx_FillTriangle(20, 20, 22, 20, 21, 22);
    CHECK(pixels[21 * 320 + 21] == expected_color(6));

    gfx_SetTransparentColor(255);
    gfx_FillScreen(0);
    gfx_ScaledSprite_NoClip(spr, 10, 10, 2, 2);
    CHECK(pixels[10 * 320 + 10] == expected_color(1));
    CHECK(pixels[11 * 320 + 11] == expected_color(1));
    CHECK(pixels[12 * 320 + 10] == expected_color(3));
    CHECK(pixels[13 * 320 + 13] == expected_color(4));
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
    CHECK(pixels[0] == expected_color(5) && pixels[3] == expected_color(9));
    gfx_SetTile(&tm, 0, 0, 1);
    CHECK(map[0] == 1 && gfx_GetTile(&tm, 0, 0) == 1);

    gfx_SetTextFGColor(7);
    gfx_SetTextBGColor(8);
    gfx_SetTextTransparentColor(255);
    gfx_SetTextScale(1, 1);
    gfx_text_calls = 0;
    gfx_PrintStringXY("Hi", 20, 30);
    CHECK(gfx_text_calls == 1 && !strcmp((char *)gfx_text_buf, "Hi"));
    CHECK(gfx_text_color == expected_color(7));
    CHECK(gfx_GetTextX() == 36 && gfx_GetTextY() == 30);
    CHECK(gfx_GetStringWidth("Hi") == 16 && gfx_GetCharWidth('x') == 8);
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
static unsigned char flash[4096];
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
    test_compression();
    host_log("host libc tests passed");
    return 0;
}
