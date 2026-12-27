// C++ half of the target test app: headers in C++, global objects, new/delete.
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <new>
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <vector>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "evo_lib.h"
#include "evo_runtime.h"

extern "C" {
void log_line(const char *s);
void leave_deep(int depth, int status);
int check_c(void);
}
int check_cxx();

struct Shape {
    virtual int area() const = 0;
    virtual ~Shape() {}
};
struct Square : Shape {
    int side;
    explicit Square(int s) : side(s) {}
    int area() const override { return side * side; }
};

struct Tracker {
    const char *name;
    explicit Tracker(const char *n) : name(n) { say("ctor"); }
    ~Tracker() { say("dtor"); }
    void say(const char *what) {
        char b[32];
        snprintf(b, sizeof b, "%s %s", name, what);
        log_line(b);
    }
};
static Tracker first("first"), second("second");

static void on_exit_handler() { log_line("atexit"); }
static int many_exits;
static void many_handler() { many_exits++; }
static void many_check() { log_line(many_exits == 40 ? "many exits 40" : "BAD many exits"); }
static void quick_first() { log_line("quick first"); }
static void quick_second() { log_line("quick second"); }

// Clang mangles main() in freestanding C++ unless it has C linkage.
extern "C" int main(int argc, char **argv) {
    if (argc != 0 || argv[0] != nullptr) return 99;
    if (!check_c()) return 98;
    if (!evo_api()->app_count && !check_cxx()) return 94;

    alignas(8) unsigned char storage[sizeof(int)];
    int *placed = new (storage) int(7);
    int *nothrow = new (std::nothrow) int(8);
    int cpp_ok = placed && nothrow && *placed == 7 && *nothrow == 8 &&
                 std::max(1, 2) == 2 && std::min(3, 2) == 2 &&
                 std::clamp(5, 0, 3) == 3 &&
                 std::abs(-3LL) == 3LL &&
                 std::fabs(std::sin(0.5f) - 0.4794255f) < 1e-3f;
    delete nothrow;
    if (!cpp_ok) return 95;

    Shape *s = new Square(6);
    int *many = new int[10];
    many[9] = s->area();
    int area = many[9];
    delete[] many;
    delete s;
    if (area != 36) return 97;

    atexit(on_exit_handler);
    atexit(many_check);
    for (int i = 0; i < 40; i++) atexit(many_handler);
    evo_console_clear();
    printf("mode %u %s\n", evo_api()->app_count, "ready");

    switch (evo_api()->app_count) {     // the harness selects the way out
    case 0: return 42;
    case 1: leave_deep(5, 7); break;
    case 2: _Exit(9);
    case 3: abort();
    case 4: assert(area == 37); break;
    case 5: { int *volatile p = new int; free(p); free(p); } break;
    case 6:
        at_quick_exit(quick_first);
        at_quick_exit(quick_second);
        quick_exit(23);
    case 7: return std::vector<int>(3).at(evo_api()->app_count);
    }
    return 96;
}
