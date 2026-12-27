/* sscanf and fscanf. A number can have up to 63 characters. */
#include <ctype.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct input {
    const char *text;           /* or, if NULL, a file */
    FILE *file;
    int count;
};

static int next(struct input *in)
{
    int c = in->text ? (unsigned char)*in->text : fgetc(in->file);
    if (in->text && c) in->text++;
    else if (in->text) c = EOF;
    if (c != EOF) in->count++;
    return c;
}

static void back(struct input *in, int c)
{
    if (c == EOF) return;
    in->count--;
    if (in->text) in->text--;
    else ungetc(c, in->file);
}

static int skip_space(struct input *in)
{
    int c;
    do c = next(in); while (c != EOF && isspace(c));
    return c;
}

static int digit(int c)
{
    if (isdigit(c)) return c - '0';
    return isalpha(c) ? tolower(c) - 'a' + 10 : 99;
}

/* Each reads a number that starts with c into buf, and returns its length. */
static int read_integer(struct input *in, int c, char *buf, int width, int *base)
{
    int n = 0, digits = 0;
    if (n < width && (c == '-' || c == '+')) { buf[n++] = (char)c; c = next(in); }
    if (n < width && c == '0' && (*base == 0 || *base == 16)) {
        buf[n++] = (char)c;
        digits++;
        c = next(in);
        if (n < width && (c | 32) == 'x') {
            buf[n++] = (char)c;
            *base = 16;
            c = next(in);
        } else if (*base == 0) {
            *base = 8;
        }
    }
    if (*base == 0) *base = 10;
    for (; n < width && c != EOF && digit(c) < *base; c = next(in), digits++) buf[n++] = (char)c;
    back(in, c);
    buf[n] = 0;
    return digits ? n : 0;
}

static int read_float(struct input *in, int c, char *buf, int width)
{
    int n = 0, digits = 0, point = 0;
    if (n < width && (c == '-' || c == '+')) { buf[n++] = (char)c; c = next(in); }
    for (; n < width && c != EOF && (isdigit(c) || (c == '.' && !point)); c = next(in)) {
        if (c == '.') point = 1; else digits++;
        buf[n++] = (char)c;
    }
    if (digits && n < width && (c | 32) == 'e') {
        buf[n++] = (char)c;
        c = next(in);
        if (n < width && (c == '-' || c == '+')) { buf[n++] = (char)c; c = next(in); }
        for (; n < width && c != EOF && isdigit(c); c = next(in)) buf[n++] = (char)c;
    }
    back(in, c);
    buf[n] = 0;
    return digits ? n : 0;
}

/* Parse the set after "%[". Returns the character after it. */
static const char *read_set(const char *f, unsigned char set[32])
{
    int invert = *f == '^', first = 1;
    memset(set, 0, 32);
    for (f += invert; *f && (*f != ']' || first); f++, first = 0) {
        unsigned from = (unsigned char)*f, to = from;
        if (f[1] == '-' && f[2] && f[2] != ']') { to = (unsigned char)f[2]; f += 2; }
        for (; from <= to; from++) set[from / 8] |= (unsigned char)(1u << (from & 7));
    }
    if (invert) for (int i = 0; i < 32; i++) set[i] = (unsigned char)~set[i];
    return *f ? f + 1 : f;
}

static void put_integer(void *to, int size, long long v)
{
    switch (size) {
    case -2: *(signed char *)to = (signed char)v; break;
    case -1: *(short *)to = (short)v; break;
    case 1:  *(long *)to = (long)v; break;
    case 2:  *(long long *)to = v; break;
    default: *(int *)to = (int)v; break;
    }
}

static int scan(struct input *in, const char *f, va_list ap)
{
    int done = 0, c;
    char buf[64];

    while (*f) {
        if (isspace((unsigned char)*f)) {
            back(in, skip_space(in));
            f++;
            continue;
        }
        if (*f != '%' || f[1] == '%') {
            c = *f == '%' ? skip_space(in) : next(in);
            f += *f == '%';
            if (c == EOF) return done ? done : EOF;
            if (c != (unsigned char)*f++) { back(in, c); return done; }
            continue;
        }
        int keep = *++f != '*', width = 0, size = 0, base = 10;
        if (!keep) f++;
        while (isdigit((unsigned char)*f)) {
            if (width < 100000000) width = width * 10 + *f - '0';
            f++;
        }
        for (;; f++) {
            if (*f == 'h') size--;
            else if (*f == 'l') size++;
            else if (*f == 'j' || *f == 'L') size = 2;
            else if (*f == 'z' || *f == 't') size = sizeof(size_t) == sizeof(long) ? 1 : 0;
            else break;
        }
        char kind = *f ? *f++ : 0;
        if (kind == 'n') {
            if (keep) put_integer(va_arg(ap, void *), size, in->count);
            continue;
        }
        unsigned char set[32];
        if (kind == '[') f = read_set(f, set);
        c = kind == 'c' || kind == '[' ? next(in) : skip_space(in);
        if (c == EOF) return done ? done : EOF;

        if (kind == 'c' || kind == 's' || kind == '[') {
            char *to = keep ? va_arg(ap, char *) : NULL;
            int n = 0, limit = width ? width : kind == 'c' ? 1 : INT_MAX;
            for (; n < limit && c != EOF; n++) {
                if (kind == 's' && isspace(c)) break;
                if (kind == '[' && !(set[c / 8] & (1u << (c & 7)))) break;
                if (to) *to++ = (char)c;
                if (n + 1 == limit) { n++; c = EOF; break; }
                c = next(in);
            }
            back(in, c);
            if (kind == 'c' ? n < limit : !n) return done;
            if (to && kind != 'c') *to = 0;
        } else if (kind == 'f' || kind == 'e' || kind == 'g' || kind == 'F' || kind == 'E' || kind == 'G') {
            if (!read_float(in, c, buf, width && width < 63 ? width : 63)) return done;
            double v = strtod(buf, NULL);
            if (keep && size == 0) *va_arg(ap, float *) = (float)v;
            else if (keep && size == 1) *va_arg(ap, double *) = v;
            else if (keep) *va_arg(ap, long double *) = v;
        } else {
            switch (kind) {
            case 'd': case 'u': break;
            case 'i': base = 0; break;
            case 'o': base = 8; break;
            case 'p': size = 1; base = 16; break;
            case 'x': case 'X': base = 16; break;
            default: back(in, c); return done;
            }
            if (!read_integer(in, c, buf, width && width < 63 ? width : 63, &base)) return done;
            if (keep) put_integer(va_arg(ap, void *), size, (long long)strtoull(buf, NULL, base));
        }
        done += keep;
    }
    return done;
}

int vsscanf(const char *__restrict s, const char *__restrict fmt, va_list ap)
{
    struct input in = { s, NULL, 0 };
    return scan(&in, fmt, ap);
}

int sscanf(const char *__restrict s, const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsscanf(s, fmt, ap);
    va_end(ap);
    return n;
}

int vfscanf(FILE *__restrict f, const char *__restrict fmt, va_list ap)
{
    struct input in = { NULL, f, 0 };
    return scan(&in, fmt, ap);
}

int fscanf(FILE *__restrict f, const char *__restrict fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfscanf(f, fmt, ap);
    va_end(ap);
    return n;
}
