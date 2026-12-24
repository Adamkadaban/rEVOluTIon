#include <ctype.h>

#define IN(c, lo, hi) ((unsigned)(c) - (unsigned)(lo) <= (unsigned)(hi) - (unsigned)(lo))

int isdigit(int c)  { return IN(c, '0', '9'); }
int islower(int c)  { return IN(c, 'a', 'z'); }
int isupper(int c)  { return IN(c, 'A', 'Z'); }
int isalpha(int c)  { return islower(c) || isupper(c); }
int isalnum(int c)  { return isalpha(c) || isdigit(c); }
int isblank(int c)  { return c == ' ' || c == '\t'; }
int iscntrl(int c)  { return IN(c, 0, 31) || c == 127; }
int isgraph(int c)  { return IN(c, 33, 126); }
int isprint(int c)  { return IN(c, 32, 126); }
int ispunct(int c)  { return isgraph(c) && !isalnum(c); }
int isspace(int c)  { return c == ' ' || IN(c, '\t', '\r'); }
int isxdigit(int c) { return isdigit(c) || IN(c, 'a', 'f') || IN(c, 'A', 'F'); }
int tolower(int c)  { return isupper(c) ? c + 32 : c; }
int toupper(int c)  { return islower(c) ? c - 32 : c; }
