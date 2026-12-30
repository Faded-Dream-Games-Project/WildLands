# ============================================================================
# WildLands - pure C99 + Raylib build
#
# Output layout (everything the game needs at runtime lives in build/bin/):
#   build/bin/wildlands          the executable
#   build/bin/assets/...         runtime assets copied from assets/
#   build/bin/saved_worlds/...   worlds saved by the player (created at runtime)
#
# Assets are NEVER compiled into the executable. At startup the game looks for
# an "assets" folder next to the executable (build/bin/assets by default) and
# loads every texture from disk. World saves live next to the executable in a
# separate "saved_worlds" folder; 'make clean' keeps that folder, while
# 'make distclean' removes it.
#
# raylib selection order (Linux/macOS):
#   1. system raylib 6.2+ found via pkg-config       -> RAYLIB_MODE=system-pkgconfig
#   2. system raylib 6.2+ headers+lib in /usr[/local] -> RAYLIB_MODE=system-header
#   3. bundled copy under RAYLIB_PATH (deps/raylib)  -> RAYLIB_MODE=bundled
#      ('make deps' clones and builds raylib 6.2)
#
# Common targets:
#   make            build executable + sync build/bin/assets
#   make deps       fetch + build bundled raylib 6.2
#   make run        build and launch build/bin/wildlands
#   make clean      remove build output (keeps build/bin/saved_worlds/)
#   make distclean  remove build/ entirely, including saved worlds
# ============================================================================

CC          ?= cc
RAYLIB_PATH ?= deps/raylib
RAYLIB_TAG  ?= 6.2
BUILD       := build
BIN_DIR     := $(BUILD)/bin
BIN         := $(BIN_DIR)/wildlands
OBJ_DIR     := $(BUILD)/obj

SRC_DIR  := src
SRCS     := $(wildcard $(SRC_DIR)/*.c)
OBJS     := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
DEPS     := $(OBJS:.o=.d)
ASSETS   := $(shell find assets -type f 2>/dev/null)
ASSETS_STAMP := $(BIN_DIR)/assets/.stamp

CFLAGS   ?= -O2
CFLAGS   += -std=c99 -Wall -Wextra -Wno-missing-field-initializers -I$(SRC_DIR)
LDFLAGS  ?=
LDLIBS   := -lGL -lX11 -lXcursor -lXrandr -lXi -lXinerama -lm -lpthread -ldl -lrt

ifeq ($(OS),Windows_NT)
    LDLIBS := -lopengl32 -lgdi32 -lwinmm -lshell32
endif

# ---- raylib detection ------------------------------------------------------
ifneq ($(OS),Windows_NT)
    PKG_CONFIG ?= pkg-config
    RL_PC_OK := $(shell $(PKG_CONFIG) --atleast-version=6.2 raylib 2>/dev/null && \
                         ! $(PKG_CONFIG) --atleast-version=7.0 raylib 2>/dev/null && echo 1)
    RL_H := $(firstword $(wildcard /usr/local/include/raylib.h /usr/include/raylib.h))
    ifneq ($(RL_H),)
        RL_OK := $(shell m=$$(sed -n 's/^#define RAYLIB_VERSION_MAJOR \([0-9][0-9]*\).*/\1/p' $(RL_H) | head -1); \
                        n=$$(sed -n 's/^#define RAYLIB_VERSION_MINOR \([0-9][0-9]*\).*/\1/p' $(RL_H) | head -1); \
                        [ -n "$$m" ] && [ "$$m" -eq 6 ] && [ "$$n" -ge 2 ] && echo 1)
    else
        RL_OK :=
    endif
endif

ifeq ($(RAYLIB_MODE),)
    ifeq ($(RL_PC_OK),1)
        RAYLIB_MODE := system-pkgconfig
    else ifeq ($(RL_OK),1)
        RAYLIB_MODE := system-header
    else
        RAYLIB_MODE := bundled
    endif
endif

ifeq ($(RAYLIB_MODE),system-pkgconfig)
    RAYLIB_CFLAGS := $(shell $(PKG_CONFIG) --cflags raylib)
    RAYLIB_LINK   := $(shell $(PKG_CONFIG) --libs raylib)
    $(info == raylib: system install ($(shell $(PKG_CONFIG) --modversion raylib)) via pkg-config)
else ifeq ($(RAYLIB_MODE),system-header)
    RL_PREFIX     := $(patsubst %/include/raylib.h,%,$(RL_H))
    RAYLIB_CFLAGS := -I$(RL_PREFIX)/include
    RAYLIB_LINK   := -L$(RL_PREFIX)/lib -lraylib
    $(info == raylib: system install at $(RL_PREFIX))
else
    RAYLIB_MODE   := bundled
    RAYLIB_CFLAGS := -I$(RAYLIB_PATH)/src
    RAYLIB_LINK   := $(RAYLIB_PATH)/src/libraylib.a
    $(info == raylib: bundled copy at $(RAYLIB_PATH) - run 'make deps' to fetch raylib $(RAYLIB_TAG))
endif

CFLAGS += $(RAYLIB_CFLAGS)

.PHONY: all deps run clean distclean regen-assets

all: $(BIN) $(ASSETS_STAMP)

$(BIN_DIR) $(OBJ_DIR):
	@mkdir -p $@

# ---- bundled raylib (optional) ---------------------------------------------
ifeq ($(RAYLIB_MODE),bundled)
RAYLIB_WAYLAND ?= 0
RL_WAYLAND := $(if $(filter 1 YES TRUE,$(RAYLIB_WAYLAND)),TRUE,FALSE)
RL_X11     := $(if $(filter 1 YES TRUE,$(RAYLIB_WAYLAND)),FALSE,TRUE)
RL_BACKEND_STAMP := $(RAYLIB_PATH)/.backend

deps: $(RAYLIB_PATH)/src/libraylib.a

$(RAYLIB_PATH)/src/libraylib.a: deps-cloned
	@want="$(RL_X11)/$(RL_WAYLAND)"; cur=""; \
	[ -f "$(RL_BACKEND_STAMP)" ] && cur=$$(cat "$(RL_BACKEND_STAMP)"); \
	if [ "$$cur" != "$$want" ]; then \
		echo "== raylib backend: X11=$(RL_X11) WAYLAND=$(RL_WAYLAND)"; \
		$(MAKE) -C $(RAYLIB_PATH)/src clean; \
		echo "$$want" > "$(RL_BACKEND_STAMP)"; \
	fi
	$(MAKE) -C $(RAYLIB_PATH)/src PLATFORM=PLATFORM_DESKTOP \
	    GLFW_LINUX_ENABLE_X11=$(RL_X11) GLFW_LINUX_ENABLE_WAYLAND=$(RL_WAYLAND) \
	    -j$$(nproc 2>/dev/null || echo 2)

deps-cloned:
	@if [ ! -d "$(RAYLIB_PATH)/src" ]; then \
		echo "== Fetching raylib $(RAYLIB_TAG) =="; \
		mkdir -p $(RAYLIB_PATH); \
		git clone --depth 1 --branch $(RAYLIB_TAG) https://github.com/raysan5/raylib.git $(RAYLIB_PATH); \
	fi
	@touch $@

$(OBJS): | $(RAYLIB_PATH)/src/libraylib.a
endif

# ---- compile / link --------------------------------------------------------
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BIN): $(OBJS) | $(BIN_DIR)
	$(CC) $(OBJS) $(RAYLIB_LINK) -o $@ $(LDFLAGS) $(LDLIBS)
	@echo "== Build OK: $(BIN)"

# ---- runtime assets: copied next to the executable, never embedded ---------
$(ASSETS_STAMP): $(ASSETS) | $(BIN_DIR)
	@rm -rf $(BIN_DIR)/assets
	@cp -R assets $(BIN_DIR)/assets
	@touch $@
	@echo "== Runtime assets synced: $(BIN_DIR)/assets"

# ---- misc ------------------------------------------------------------------
run: all
	./$(BIN)

regen-assets:
	python3 tools/gen_assets.py

SAVES_DIR := $(BIN_DIR)/saved_worlds

clean:
	@if [ -d "$(SAVES_DIR)" ]; then \
		find $(BUILD) -mindepth 1 -maxdepth 1 ! -name bin -exec rm -rf {} +; \
		find $(BIN_DIR) -mindepth 1 -maxdepth 1 ! -name saved_worlds -exec rm -rf {} +; \
		echo "== Cleaned build output (kept $(SAVES_DIR))"; \
	else \
		rm -rf $(BUILD); \
	fi

distclean:
	rm -rf $(BUILD)

-include $(DEPS)

.PHONY: test
test:
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	$(CC) $(CFLAGS) -UNDEBUG tests/storage.c src/save.c -o "$$dir/storage"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/items.c src/blocks.c src/items.c src/inventory.c src/crafting.c -o "$$dir/items"; \
	cd "$$dir" && ./storage && ./items
