# Diatom.
#
# Port selection is COMPILE-TIME: one binary per device, the port linked in.
# No plugin mechanism -- nobody swaps a device backend at runtime on a handheld,
# and an abstraction with no consumer is a tax (register §0).
#
#   make                 desktop build (SDL2), the development target
#   make PORT=h700       device build for the Anbernic H700 handhelds on BaseOS
#                        (build/build-diatom.sh sets CC and the libraries)

PORT ?= desktop

CC      ?= cc
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -O2
CFLAGS  += -Iinclude -Isrc -Ivendor/rcheevos/include
# Header dependency tracking. Without it, changing a struct in diatom.h leaves
# stale objects calling through old member offsets - which on 2026-08-26 turned
# serialize_size() into a call to a different function entirely and made state
# saving report "no state" while every freshly built file was correct.
CFLAGS  += -MMD -MP
# zlib for zipped ROMs (src/zip.c), on every port
LDFLAGS += -lz

# Objects live under build/$(PORT)/ so host and cross builds cannot collide:
# a leftover x86 main.o in a device link fails late and confusingly.
BUILD := build/$(PORT)
SRC   := src/main.c src/cheevos.c src/core.c src/env.c src/scale.c src/audio.c src/save.c src/proto.c src/options.c src/zip.c src/levels.c port/$(PORT).c
OBJ   := $(SRC:%.c=$(BUILD)/%.o)
BIN   := $(BUILD)/diatom

# rcheevos, vendored as the achievement evaluator. Listed rather than
# wildcarded: a file appearing in vendor/ should be a decision recorded in its
# README, not something the build picks up because it happens to be on disk.
RC_DIR := vendor/rcheevos
RC_SRC := \
  $(RC_DIR)/src/rc_compat.c $(RC_DIR)/src/rc_util.c $(RC_DIR)/src/rc_version.c \
  $(RC_DIR)/src/rhash/md5.c \
  $(RC_DIR)/src/rcheevos/alloc.c $(RC_DIR)/src/rcheevos/condition.c \
  $(RC_DIR)/src/rcheevos/condset.c $(RC_DIR)/src/rcheevos/consoleinfo.c \
  $(RC_DIR)/src/rcheevos/format.c $(RC_DIR)/src/rcheevos/lboard.c \
  $(RC_DIR)/src/rcheevos/memref.c $(RC_DIR)/src/rcheevos/operand.c \
  $(RC_DIR)/src/rcheevos/rc_validate.c $(RC_DIR)/src/rcheevos/richpresence.c \
  $(RC_DIR)/src/rcheevos/runtime.c $(RC_DIR)/src/rcheevos/runtime_progress.c \
  $(RC_DIR)/src/rcheevos/trigger.c $(RC_DIR)/src/rcheevos/value.c
RC_OBJ := $(RC_SRC:%.c=$(BUILD)/%.o)

# Someone else's code, compiled on its own terms. -Wall -Wextra is a rule this
# project holds itself to; applying it to a dependency only produces noise that
# cannot be fixed here, because vendor/rcheevos/README.md forbids patching -
# a local fix there goes invisible at the next update.
#
# -DRC_DISABLE_LUA is not a preference: rich presence is the only thing that
# wants Lua, Diatom has no Lua, and upstream's own package sets the same define.
RC_CFLAGS := -std=gnu11 -O2 -MMD -MP -DRC_DISABLE_LUA \
             -I$(RC_DIR)/include -I$(RC_DIR)/src
$(RC_OBJ): CFLAGS := $(RC_CFLAGS)

ifeq ($(PORT),desktop)
  # sdl2-config ships with SDL2 itself; pkg-config is a separate install and is
  # not always present. Prefer the one that comes with the dependency.
  SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2 2>/dev/null)
  SDL_LIBS   := $(shell sdl2-config --libs   2>/dev/null || pkg-config --libs   sdl2 2>/dev/null)
  ifeq ($(strip $(SDL_LIBS)),)
    $(error SDL2 not found: install it, or put sdl2-config/pkg-config on PATH)
  endif
  CFLAGS  += $(SDL_CFLAGS)
  LDFLAGS += $(SDL_LIBS)
  # dlopen lives in libc on macOS and on modern glibc; -ldl is harmless where
  # it exists and absent where it does not. libm is separate on Linux, and
  # macOS links it anyway: the resampler's cos() failed to link in a Linux
  # build on 2026-10-01 without it.
  ifeq ($(shell uname -s),Linux)
    LDFLAGS += -ldl -lpthread -lm
  endif
endif

ifeq ($(PORT),h700)
  # Anbernic H700 handhelds on BaseOS: built against a bundled SDL2 (audio, events,
  # clock only), display through fbdev.
  PKG_CONFIG ?= pkg-config
  CFLAGS  += $(shell $(PKG_CONFIG) --cflags sdl2)
  LDFLAGS += $(shell $(PKG_CONFIG) --libs sdl2) -lm -ldl -lpthread
endif

.PHONY: all clean check-seam

all: $(BIN)

$(BIN): $(OBJ) $(RC_OBJ)
	@mkdir -p $(BUILD)
	$(CC) -o $@ $(OBJ) $(RC_OBJ) $(LDFLAGS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# The port interface's seam test, mechanized: no port may include libretro.h
# or rcheevos.
check-seam:
	@if grep -nE '^[[:space:]]*#[[:space:]]*include.*libretro\.h' \
	        port/*.c include/*.h 2>/dev/null; then \
		echo "FAIL: a port or the port header includes libretro.h"; \
		exit 1; \
	else \
		echo "ok: no port includes libretro.h"; \
	fi
	@# Keeping achievements in the frontend made rcheevos a second thing on
	@# the frontend's side of the seam, and this is the check that guards
	@# it. A port reaching for it would be reaching past the frontend for
	@# the core's memory.
	@if grep -nE '^[[:space:]]*#[[:space:]]*include.*(rc_|rcheevos|rhash)' \
	        port/*.c include/*.h 2>/dev/null; then \
		echo "FAIL: a port or the port header includes rcheevos"; \
		exit 1; \
	else \
		echo "ok: no port includes rcheevos"; \
	fi

clean:
	rm -rf build

# At the END, after `all:` is established: an included .d file's first rule
# would otherwise become the default goal, and `make` would silently build one
# object and stop - which it did, on 2026-08-26, and looked exactly like the
# docker mtime staleness it was added to prevent.
-include $(OBJ:.o=.d) $(RC_OBJ:.o=.d)
