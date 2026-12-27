# Build rules for an app project. Set the variables and include this file; see
# api/README.md. Targets: all, image, install, clean.
EVO_API := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
NAME ?= app
TITLE ?= $(NAME)
PYTHON ?= python3
USE_LIBC ?= auto
# Least heap the app needs, and the size of its stack, in bytes.
HEAP_MIN ?= 0
STACK_SIZE ?= 0x4000
# DIRECT_SCREEN = 1 draws on the screen without a back buffer (150 KiB more RAM).
# By default programs that use GraphX do.
DIRECT_SCREEN ?= auto
export NAME TITLE DESCRIPTION ICON APP_SOURCES CFLAGS EXTRA_CFLAGS CXXFLAGS USE_LIBC
export HEAP_MIN STACK_SIZE DIRECT_SCREEN FILES FILE_NAME FILE_PREFIX
ifneq ($(origin CC),default)
export CC
endif
ifneq ($(origin LD),default)
export LD
endif
.PHONY: all image install clean
all:
	$(PYTHON) "$(EVO_API)project.py" package
image install clean:
	$(PYTHON) "$(EVO_API)project.py" $@
