# C runtime for Evo apps: sources, flags and a build rule.
#
# From an app makefile:
#     EVO_API := path/to/api
#     include $(EVO_API)/libc/libc.mk
# then compile with $(EVO_CFLAGS) and link in this order:
#     $(EVO_CRT0) <app objects> $(EVO_LIBC) $(EVO_LIBGCC)
# In C++, declare main as `extern "C" int main()`: Clang mangles it otherwise.
#
# Standalone: make -f api/libc/libc.mk evo-libc

EVO_API         ?= $(patsubst %/,%,$(dir $(lastword $(MAKEFILE_LIST))))/..
EVO_CROSS       ?= arm-none-eabi-
EVO_CC          ?= $(EVO_CROSS)gcc
EVO_AR          ?= $(EVO_CROSS)ar
EVO_LIBC_BUILD  ?= build/libc

EVO_ARCH_FLAGS  := -mcpu=cortex-m33+nodsp -mthumb -mfloat-abi=soft
EVO_INCLUDES    := -I$(EVO_API)/include -I$(EVO_API)/include/c++ -I$(EVO_API)
EVO_CFLAGS      := $(EVO_ARCH_FLAGS) -Os -fno-pic -fno-pie -mword-relocations \
                   -ffreestanding -ffunction-sections -fdata-sections \
                   -fno-stack-protector -fno-asynchronous-unwind-tables \
                   -fno-unwind-tables -fno-common $(EVO_INCLUDES)
EVO_CXXFLAGS    := $(EVO_CFLAGS) -fno-exceptions -fno-rtti -fno-threadsafe-statics
EVO_LIBC_CFLAGS ?= -std=gnu11 -Wall -Wextra

EVO_CRT0_SRC    := $(EVO_API)/crt0.S
EVO_LIBC_NAMES  := abi compression console ctype graphx keypadc malloc math printf runtime stdbit stdlib string time
EVO_LIBC_SRCS   := $(EVO_LIBC_NAMES:%=$(EVO_API)/libc/%.c)
EVO_LIBC_HDRS   := $(wildcard $(EVO_API)/*.h $(EVO_API)/include/*.h $(EVO_API)/libc/*.h)
EVO_LIBC_OBJS   := $(EVO_LIBC_NAMES:%=$(EVO_LIBC_BUILD)/%.o)

EVO_CRT0        := $(EVO_LIBC_BUILD)/crt0.o
EVO_LIBC        := $(EVO_LIBC_BUILD)/libevoc.a
# crt0.S provides __aeabi_uldivmod; libgcc supplies other compiler runtime
# helpers (soft float, 64-bit division, popcount, etc.).
EVO_LIBGCC       ?= $(shell $(EVO_CC) $(EVO_ARCH_FLAGS) -print-libgcc-file-name 2>/dev/null)

$(EVO_LIBC_BUILD)/%.o: $(EVO_API)/libc/%.c $(EVO_LIBC_HDRS)
	@mkdir -p $(@D)
	$(EVO_CC) $(EVO_CFLAGS) $(EVO_LIBC_CFLAGS) -c $< -o $@

$(EVO_CRT0): $(EVO_CRT0_SRC)
	@mkdir -p $(@D)
	$(EVO_CC) $(EVO_ARCH_FLAGS) -c $< -o $@

$(EVO_LIBC): $(EVO_LIBC_OBJS)
	rm -f $@
	$(EVO_AR) rcs $@ $^

.PHONY: evo-libc
evo-libc: $(EVO_CRT0) $(EVO_LIBC)
