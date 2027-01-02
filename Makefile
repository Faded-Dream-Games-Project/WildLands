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
# Windows cross build (see the `windows` target below)
CROSS_CC     ?= x86_64-w64-mingw32-gcc-posix
CROSS_AR     ?= x86_64-w64-mingw32-ar
CROSS_RANLIB ?= x86_64-w64-mingw32-ranlib
WIN_DIR      ?= build-win
RAYLIB_WIN_PATH ?= deps/raylib-win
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
CFLAGS   += -std=c99 -Wall -Wextra -Wno-missing-field-initializers -Wshadow -Wcast-qual -Wmissing-prototypes -I$(SRC_DIR)
LDFLAGS  ?=
LDLIBS   := -lGL -lX11 -lXcursor -lXrandr -lXi -lXinerama -lm -ldl -lrt

ifeq ($(OS),Windows_NT)
    LDLIBS := -lopengl32 -lgdi32 -lwinmm -lshell32
endif

LDLIBS += -lz -lpthread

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
else ifeq ($(RAYLIB_MODE),bundled-win)
    RAYLIB_CFLAGS := -I$(RAYLIB_WIN_PATH)/src
    RAYLIB_LINK   := $(RAYLIB_WIN_PATH)/src/libraylib.a
    $(info == raylib: Windows cross build at $(RAYLIB_WIN_PATH))
else
    RAYLIB_MODE   := bundled
    RAYLIB_CFLAGS := -I$(RAYLIB_PATH)/src
    RAYLIB_LINK   := $(RAYLIB_PATH)/src/libraylib.a
    $(info == raylib: bundled copy at $(RAYLIB_PATH) - run 'make deps' to fetch raylib $(RAYLIB_TAG))
endif

CFLAGS += $(RAYLIB_CFLAGS)

# Classic MiniZip for portable, streamed world bundles. Prefer distro builds,
# except in the Windows cross build: the system headers pull in a zlib the
# cross compiler cannot see, so that always uses the bundled copy.
ifeq ($(RAYLIB_MODE),bundled-win)
    MINIZIP_SYSTEM :=
else ifneq ($(shell pkg-config --exists minizip 2>/dev/null && echo yes),)
    MINIZIP_SYSTEM := 1
endif
ifneq ($(MINIZIP_SYSTEM),)
    CFLAGS += $(shell pkg-config --cflags minizip)
    ZIP_LINK := $(shell pkg-config --libs minizip)
else
    ZIP_DIR := deps/zlib-1.3.1/contrib/minizip
    ZIP_LIB := $(BUILD)/libminizip.a
    CFLAGS += -I$(ZIP_DIR)
    ZIP_LINK := $(ZIP_LIB)
endif

.PHONY: all deps run clean distclean regen-assets

all: $(BIN) $(ASSETS_STAMP)

$(BIN_DIR) $(OBJ_DIR):
	@mkdir -p $@

ifneq ($(ZIP_LIB),)
deps: $(ZIP_LIB)
$(ZIP_DIR)/.ready:
	@mkdir -p deps
	curl -fsSL https://zlib.net/fossils/zlib-1.3.1.tar.gz -o deps/zlib.tar.gz || \
	    curl -fsSL https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz \
	        -o deps/zlib.tar.gz
	@echo "9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23  deps/zlib.tar.gz" | sha256sum -c -
	tar -xzf deps/zlib.tar.gz -C deps zlib-1.3.1
	@touch $@

# ZIP_WITH_ZLIB=1 also compiles zlib itself into the archive (the Windows
# cross build has no system zlib to link against), so its headers come from
# the extracted tree too.
ifeq ($(ZIP_WITH_ZLIB),1)
    CFLAGS += -I$(ZIP_DIR)/../..
endif
$(ZIP_LIB): $(ZIP_DIR)/.ready | $(OBJ_DIR)
	@objs=""; \
	for name in ioapi zip unzip; do \
	    $(CC) -O2 -D_FILE_OFFSET_BITS=64 -I$(ZIP_DIR)/../.. -c $(ZIP_DIR)/$$name.c \
	        -o $(OBJ_DIR)/$$name.o || exit 1; \
	    objs="$$objs $(OBJ_DIR)/$$name.o"; \
	done; \
	if [ "$(ZIP_WITH_ZLIB)" = 1 ]; then \
	    for name in adler32 crc32 deflate infback inffast inflate inftrees trees zutil compress uncompr gzclose gzlib gzread gzwrite; do \
	        $(CC) -O2 -c $(ZIP_DIR)/../../$$name.c -o $(OBJ_DIR)/z-$$name.o || exit 1; \
	        objs="$$objs $(OBJ_DIR)/z-$$name.o"; \
	    done; \
	fi; \
	$(AR) rcs $@ $$objs

$(OBJ_DIR)/bundle.o: $(ZIP_LIB)
endif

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

$(BIN): $(OBJS) $(ZIP_LIB) | $(BIN_DIR)
	$(CC) $(OBJS) $(RAYLIB_LINK) $(ZIP_LINK) -o $@ $(LDFLAGS) $(LDLIBS)
	@echo "== Build OK: $(BIN)"

# ---- Windows cross build (MinGW-w64) ----------------------------------------
# Cross-compiles the game and its own bundled raylib for 64-bit Windows
# (variables above; output: build-win/bin/wildlands.exe with assets/).

.PHONY: windows deps-win
# BIN is passed so the link rule itself targets the .exe name (the mingw
# driver appends .exe to extension-less outputs, which would leave make's
# idea of the target missing).
windows: | $(RAYLIB_WIN_PATH)/src/libraylib.a
	$(MAKE) $(WIN_DIR)/bin/wildlands.exe $(WIN_DIR)/bin/assets/.stamp \
	    CC=$(CROSS_CC) AR=$(CROSS_AR) BUILD=$(WIN_DIR) RAYLIB_MODE=bundled-win \
	    BIN=$(WIN_DIR)/bin/wildlands.exe \
	    ZIP_WITH_ZLIB=1 LDFLAGS=-static \
	    LDLIBS="-lopengl32 -lgdi32 -lwinmm -lshell32 -lws2_32 -lpthread"
	@echo "== Windows build: $(WIN_DIR)/bin/wildlands.exe"

deps-win: $(RAYLIB_WIN_PATH)/src/libraylib.a

$(RAYLIB_WIN_PATH)/.cloned:
	@if [ ! -d "$(RAYLIB_WIN_PATH)/src" ]; then \
		echo "== Fetching raylib $(RAYLIB_TAG) for the Windows build =="; \
		mkdir -p $(RAYLIB_WIN_PATH); \
		git clone --depth 1 --branch $(RAYLIB_TAG) https://github.com/raysan5/raylib.git $(RAYLIB_WIN_PATH); \
	fi
	@touch $@

$(RAYLIB_WIN_PATH)/src/libraylib.a: | $(RAYLIB_WIN_PATH)/.cloned
	$(MAKE) -C $(RAYLIB_WIN_PATH)/src PLATFORM=PLATFORM_DESKTOP PLATFORM_OS=WINDOWS \
	    CC=$(CROSS_CC) AR=$(CROSS_AR) RANLIB=$(CROSS_RANLIB) -j$$(nproc 2>/dev/null || echo 2)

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
	PYTHONDONTWRITEBYTECODE=1 python3 tools/gen_workshop.py
	python3 tools/gen_hud.py
	python3 tools/gen_models.py
	python3 tools/gen_audio.py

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

SCALE_SOURCES := $(addprefix src/,world.c terrain.c ecology.c landmarks.c fluids.c visibility.c render.c sky.c weather.c simulation.c horizon.c mesher.c noise.c blocks.c block_models.c save.c survival.c background_save.c progress.c mods.c items.c creatures.c)

.PHONY: test
test: $(ZIP_LIB)
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	$(CC) $(CFLAGS) -UNDEBUG tests/storage.c src/save.c src/survival.c src/progress.c -lz -lm -o "$$dir/storage"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/items.c src/blocks.c src/items.c src/inventory.c src/crafting.c src/mods.c src/creatures.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/items"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/survival.c src/survival.c -lm -o "$$dir/survival"; \
	$(CC) $(CFLAGS) -DRAYMATH_STATIC_INLINE -UNDEBUG tests/combat.c src/combat.c src/ecs.c src/items.c src/blocks.c src/mods.c src/creatures.c src/survival.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -lm -o "$$dir/combat"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/bundles.c src/save.c src/survival.c src/progress.c src/bundle.c $(ZIP_LINK) -lz -lm -o "$$dir/bundles"; \
	$(CC) $(CFLAGS) -DRAYMATH_STATIC_INLINE -UNDEBUG tests/ecs.c src/ecs.c -lm -o "$$dir/ecs"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/creatures.c src/creatures.c src/items.c src/blocks.c src/mods.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -lm -o "$$dir/creatures"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/quest.c src/quest.c src/items.c src/blocks.c src/mods.c src/creatures.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -lm -o "$$dir/quest"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/skills.c src/skills.c src/progress.c src/items.c src/blocks.c src/mods.c src/creatures.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -lm -o "$$dir/skills"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/progress.c src/progress.c src/items.c src/blocks.c src/mods.c src/creatures.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -lm -o "$$dir/progress"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/enchant.c src/enchant.c src/items.c src/blocks.c src/mods.c src/creatures.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -lm -o "$$dir/enchant"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/audio.c src/audio.c src/mods.c src/creatures.c src/items.c src/blocks.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/audio"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/i18n.c src/i18n.c src/crash.c src/audio.c src/ui.c src/mods.c src/creatures.c src/items.c src/blocks.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/i18n"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/mods.c src/mods.c src/creatures.c src/items.c src/blocks.c src/inventory.c src/crafting.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/mods"; \
	$(CC) $(CFLAGS) -DRAYMATH_STATIC_INLINE -UNDEBUG tests/net.c src/net.c -lm -lpthread -o "$$dir/net"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/command.c src/command.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/command"; \
	$(CC) $(CFLAGS) -DRAYMATH_STATIC_INLINE -UNDEBUG tests/remote.c src/net.c src/remote.c src/quest.c src/skills.c src/ecs.c src/pathfind.c src/drops.c src/combat.c src/rig.c src/enchant.c src/survival_env.c src/audio.c src/inventory.c src/crafting.c src/recipes.c src/machines.c src/workshop.c src/building.c src/player.c src/viewmodel.c src/entity.c $(SCALE_SOURCES) $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/remote"; \
	$(CC) $(CFLAGS) -DRAYMATH_STATIC_INLINE -UNDEBUG tests/pathfind.c src/pathfind.c -lm -o "$$dir/pathfind"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/scale.c $(SCALE_SOURCES) $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/scale"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/input.c src/player.c src/settings.c $(SCALE_SOURCES) $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/input"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/workshop.c src/workshop.c src/quest.c src/skills.c src/combat.c src/ecs.c src/rig.c src/viewmodel.c src/pathfind.c src/player.c src/entity.c src/building.c src/machines.c src/recipes.c src/drops.c src/inventory.c src/crafting.c src/survival_env.c src/enchant.c src/audio.c src/net.c $(SCALE_SOURCES) $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/workshop"; \
	cd "$$dir" && ./storage && ./items && ./survival && ./combat && ./bundles && ./ecs && ./creatures && ./quest && ./skills && ./progress && ./enchant && ./audio "$(CURDIR)/assets" && ./i18n "$(CURDIR)/assets" && ./mods "$$dir" && ./net && ./command && ./remote && ./pathfind && ./scale && ./workshop

.PHONY: test-ui
test-ui: $(filter-out $(OBJ_DIR)/main.o,$(OBJS)) $(ZIP_LIB)
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	$(CC) $(CFLAGS) -UNDEBUG tests/menu.c $(OBJ_DIR)/sky.o $(OBJ_DIR)/menu.o $(OBJ_DIR)/settings.o $(OBJ_DIR)/ui.o $(OBJ_DIR)/save.o $(OBJ_DIR)/survival.o $(OBJ_DIR)/progress.o $(OBJ_DIR)/i18n.o $(OBJ_DIR)/mods.o $(OBJ_DIR)/creatures.o $(OBJ_DIR)/items.o $(OBJ_DIR)/blocks.o $(OBJ_DIR)/net.o $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/menu"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/workshop_ui.c $(filter-out $(OBJ_DIR)/main.o,$(OBJS)) $(RAYLIB_LINK) $(ZIP_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/workshop_ui"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/input.c src/player.c src/settings.c $(SCALE_SOURCES) $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/input"; \
	$(CC) $(CFLAGS) -UNDEBUG tests/rig.c src/rig.c src/viewmodel.c src/blocks.c src/items.c src/mods.c src/creatures.c $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/rig"; \
	cd "$$dir" && ./menu "$(CURDIR)/assets" && ./input && WILDLANDS_ASSETS="$(CURDIR)/assets" ./workshop_ui "$(CURDIR)/$(BIN)" && ./rig "$(CURDIR)/assets"

.PHONY: test-scale-large
test-scale-large:
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	$(CC) $(CFLAGS) -UNDEBUG tests/large_save.c $(SCALE_SOURCES) src/survival_env.c src/crafting.c src/inventory.c -lz $(RAYLIB_LINK) $(LDFLAGS) $(LDLIBS) -o "$$dir/large"; \
	cd "$$dir" && ./large
