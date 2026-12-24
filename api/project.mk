EVO_API := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
NAME ?= app
TITLE ?= $(NAME)
PYTHON ?= python3
USE_LIBC ?= auto
export NAME TITLE DESCRIPTION ICON APP_SOURCES CFLAGS EXTRA_CFLAGS CXXFLAGS USE_LIBC
ifneq ($(origin CC),default)
export CC
endif
ifneq ($(origin LD),default)
export LD
endif
.PHONY: all image clean
all: image
	$(PYTHON) "$(EVO_API)project.py" package
image:
	$(PYTHON) "$(EVO_API)project.py" image
clean:
	$(PYTHON) "$(EVO_API)project.py" clean
