import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))
import evimg  # noqa: E402
import build_app  # noqa: E402


def run_project(project, env_overrides=None):
    env = os.environ.copy()
    env.update({"NAME": "testapp", "TITLE": "Test App"})
    if env_overrides:
        env.update(env_overrides)
    subprocess.run([sys.executable, str(REPO / "api" / "project.py"), "image"],
                   cwd=project, env=env, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    data = (project / "bin" / "testapp.bin").read_bytes()
    evimg.validate(data)
    return data


class ProjectBuildTests(unittest.TestCase):
    def test_auto_libc_ignores_main_in_comment(self):
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as td:
            project = pathlib.Path(td)
            (project / "src").mkdir()
            (project / "src" / "main.c").write_text(
                '#include "evo_api.h"\n/* does not define main() */\n'
                'EVO_ENTRY { return 0; }\n')
            run_project(project, {"USE_LIBC": "auto"})

    def test_ordinary_cpp_main_builds(self):
        compilers = [c for c in ("arm-none-eabi-gcc", "arm-linux-gnueabihf-gcc") if shutil.which(c)]
        if not compilers:
            self.skipTest("no ARM C/C++ compiler")
        for compiler in compilers:
            with self.subTest(compiler=compiler):
                with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as td:
                    project = pathlib.Path(td)
                    (project / "src").mkdir()
                    (project / "src" / "main.cpp").write_text(
                        "int main() { return 0; }\n")
                    run_project(project, {"USE_LIBC": "auto", "CC": compiler})

    def test_build_app_links_compiler_runtime(self):
        compilers = [c for c in ("arm-none-eabi-gcc", "arm-linux-gnueabihf-gcc") if shutil.which(c)]
        if not compilers:
            self.skipTest("no ARM C compiler")
        source_text = (
            '#include "evo_api.h"\n'
            'EVO_ENTRY {\n'
            '    volatile unsigned bits = 0xF0F0u;\n'
            '    volatile float f = 1.25f;\n'
            '    volatile long long n = -1234567890123LL;\n'
            '    volatile double d = (double)f;\n'
            '    if (__builtin_popcount(bits) != 8 || d != 1.25 || n / 7 != -176366841446LL)\n'
            '        return 1;\n'
            '    return 0;\n'
            '}\n')
        for compiler in compilers:
            with self.subTest(compiler=compiler):
                with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as td:
                    src = pathlib.Path(td) / "app.c"
                    out = pathlib.Path(td) / "app.bin"
                    src.write_text(source_text)
                    data = build_app.build_app(src, out, cc=compiler)
                    evimg.validate(data)


    def test_libc_headers_compile_and_formats_are_typed(self):
        compilers = [c for c in ("arm-none-eabi-gcc", "clang") if shutil.which(c)]
        if not compilers:
            self.skipTest("no ARM C/C++ compiler")
        c_text = r'''#include <inttypes.h>
#include <limits.h>
#include <stdbit.h>
#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <byteswap.h>
#include <alloca.h>
int check_formats(void) {
    int32_t i32 = -1; uint32_t u32 = 1; int_least32_t l32 = -1;
    int_fast32_t f32 = -1; int64_t i64 = -1; uint64_t u64 = 1;
    intptr_t ip = -1; uintptr_t up = 1; intmax_t im = -1; uintmax_t um = 1;
    unsigned char uc = 1; unsigned long ul = 1; unsigned long long ull = 1;
    int r; int *p = alloca(sizeof *p); p[0] = 0;
    char buf[128];
    int8_t i8; uint8_t u8; int16_t i16; uint16_t u16; int64_t i64s; uint64_t u64s;
    int_least32_t l32s; uint_least32_t ul32; int_fast8_t f8; uint_fast8_t uf8;
    int_fast16_t f16; uint_fast16_t uf16; int_fast32_t f32s; uint_fast32_t uf32;
    int_fast64_t f64; uint_fast64_t uf64;
    int sscanf(const char *, const char *, ...);
    int nfmt = snprintf(buf, sizeof buf,
        "%" PRId32 " %" PRIu32 " %" PRIdLEAST32 " %" PRIdFAST32
        " %" PRId64 " %" PRIu64 " %" PRIdPTR " %" PRIuPTR
        " %" PRIdMAX " %" PRIuMAX " %" PRIu8 " %" PRIu64,
        i32, u32, l32, f32, i64, u64, ip, up, im, um, uc, ull);
    int scans = sscanf("1", "%" SCNd8 "%" SCNu8 "%" SCNd16 "%" SCNu16
        "%" SCNd32 "%" SCNu32 "%" SCNd64 "%" SCNu64
        "%" SCNdFAST8 "%" SCNuFAST8 "%" SCNdFAST16 "%" SCNuFAST16
        "%" SCNdFAST32 "%" SCNuFAST32 "%" SCNdFAST64 "%" SCNuFAST64
        "%" SCNdLEAST32 "%" SCNuLEAST32 "%" SCNdMAX "%" SCNuMAX
        "%" SCNdPTR "%" SCNuPTR,
        &i8, &u8, &i16, &u16, &i32, &u32, &i64s, &u64s,
        &f8, &uf8, &f16, &uf16, &f32s, &uf32, &f64, &uf64,
        &l32s, &ul32, &im, &um, &ip, &up);
    return nfmt + scans
        + (int)stdc_count_ones(uc) + (int)stdc_count_ones(ul)
        + (int)stdc_count_ones(ull) + (int)bswap_32(u32)
        + ckd_add(&r, 1, 2) + (int)stdc_bit_floor(ul) + (int)*p;
}
'''
        cpp_text = r'''#include <stdbit.h>
#include <inttypes.h>
#include <stdio.h>
int check_cpp() {
    unsigned char uc = 3; unsigned long ul = 7; unsigned long long ull = 9;
    char buf[32];
    snprintf(buf, sizeof buf, "%" PRId32 " %" PRIu64, (int32_t)1, 2ULL);
    return stdc_count_ones(uc) + stdc_count_ones(ul) + stdc_count_ones(ull)
        + stdc_leading_zeros(uc) + stdc_bit_width(ull)
        + (int)stdc_bit_ceil(ull) + (int)stdc_bit_floor(ul)
        + (stdc_has_single_bit(ull) ? 1 : 0);
}
'''
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as td:
            td = pathlib.Path(td)
            (td / "t.c").write_text(c_text)
            (td / "t.cpp").write_text(cpp_text)
            for compiler in compilers:
                with self.subTest(compiler=compiler):
                    if compiler == "clang":
                        arch = ["--target=armv8m.main-none-eabi", "-mcpu=cortex-m33+nodsp+nofp"]
                    else:
                        arch = ["-mcpu=cortex-m33+nodsp"]
                    base = arch + ["-mthumb", "-mfloat-abi=soft",
                                   "-I", str(REPO / "api" / "include"),
                                   "-I", str(REPO / "api")]
                    subprocess.run([compiler, *base, "-std=gnu11", "-Wall", "-Wextra",
                                    "-Werror", "-Wformat=2", "-fsyntax-only",
                                    str(td / "t.c")], check=True,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                                   text=True)
                    subprocess.run([compiler, *base, "-x", "c++", "-std=gnu++17",
                                    "-Wall", "-Wextra", "-Werror", "-Wformat=2",
                                    "-fsyntax-only", str(td / "t.cpp")], check=True,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                                   text=True)

    def test_compat_c_and_cpp_headers_compile(self):
        compilers = [c for c in ("arm-none-eabi-gcc", "clang") if shutil.which(c)]
        cxx = [c for c in ("arm-none-eabi-g++", "clang++") if shutil.which(c)]
        if not compilers or not cxx:
            self.skipTest("no ARM C/C++ compiler")
        c_text = r'''#include <compression.h>
#include <graphx.h>
#include <keypadc.h>
#include <math.h>
#include <time.h>
int check_compat(void) {
    gfx_region_t r = {0, 0, 1, 1};
    gfx_tilemap_t tm = {0};
    (void)tm; (void)r;
    return (int)clock() + (int)time(0) + (int)gfx_GetClipRegion(&r)
        + (int)gfx_RGBTo1555(1, 2, 3) + (int)kb_AnyKey()
        + (int)sqrtf(4.0f) + (int)sinf(0.5f) + (int)kb_Config;
}
'''
        cpp_text = r'''#include <new>
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <climits>
#include <cassert>
#include <ctime>
#include <cmath>
#include <utility>
#include <algorithm>
struct S { int v; };
int check_cpp() {
    alignas(16) unsigned char buf[sizeof(S)];
    S *s = new (buf) S{std::clamp(5, 0, 3)};
    int *p = new (std::nothrow) int(2);
    int result = s->v + (p ? *p : 0) + std::max(1, 2)
        + std::min(3, 4) + (int)std::abs(-7LL)
        + (int)std::fabs(std::sin(0.5f)) + (int)std::strlen("ab")
        + std::isdigit('3') + (int)std::sqrt(9.0f);
    delete p;
    return result;
}
'''
        with tempfile.TemporaryDirectory(dir=pathlib.Path(__file__).parent) as td:
            td = pathlib.Path(td)
            (td / "c.c").write_text(c_text)
            (td / "cpp.cpp").write_text(cpp_text)
            for compiler in compilers:
                with self.subTest(compiler=compiler):
                    arch = (["--target=armv8m.main-none-eabi", "-mcpu=cortex-m33+nodsp+nofp"]
                            if compiler == "clang" else ["-mcpu=cortex-m33+nodsp"])
                    subprocess.run([compiler, *arch, "-mthumb", "-mfloat-abi=soft",
                                    "-I", str(REPO / "api/include"), "-std=gnu11",
                                    "-Wall", "-Wextra", "-Werror", "-fsyntax-only",
                                    str(td / "c.c")], check=True,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
            for compiler in cxx:
                with self.subTest(compiler=compiler):
                    arch = (["--target=armv8m.main-none-eabi", "-mcpu=cortex-m33+nodsp+nofp"]
                            if compiler == "clang++" else ["-mcpu=cortex-m33+nodsp"])
                    subprocess.run([compiler, *arch, "-mthumb", "-mfloat-abi=soft",
                                    "-I", str(REPO / "api/include"),
                                    "-I", str(REPO / "api/include/c++"),
                                    "-std=gnu++17", "-fno-exceptions", "-fno-rtti",
                                    "-fno-threadsafe-statics", "-Wall", "-Wextra", "-Werror",
                                    "-fsyntax-only", str(td / "cpp.cpp")], check=True,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)


if __name__ == "__main__":
    unittest.main()
