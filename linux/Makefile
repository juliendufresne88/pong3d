# Pong 3D et Nibbles 3D — clients Linux natifs (CachyOS / Arch x86_64).
# Pas de CMake : gcc/clang + SDL2 + OpenGL.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/..)
LINUX := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
BUILD := $(LINUX)/build
CC ?= gcc
CXX ?= g++

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || echo -I/usr/include/SDL2 -D_REENTRANT)
SDL_LIBS := $(shell pkg-config --libs sdl2 2>/dev/null || echo -lSDL2)
GL_LIBS := -lGL -lm -ldl -lpthread

CORE_SRCS := \
	$(ROOT)/core/src/game.c \
	$(ROOT)/core/src/scene.c \
	$(ROOT)/core/src/paddles.c \
	$(ROOT)/core/src/ball.c \
	$(ROOT)/core/src/intro.c \
	$(ROOT)/core/src/physics.c \
	$(ROOT)/core/src/ai.c \
	$(ROOT)/core/src/menu.c \
	$(ROOT)/core/src/font.c \
	$(ROOT)/core/src/math3d.c \
	$(ROOT)/core/src/mesh.c \
	$(ROOT)/core/src/audio.c \
	$(ROOT)/core/src/settings.c \
	$(ROOT)/core/src/world.c \
	$(ROOT)/core/src/pad.c \
	$(ROOT)/core/src/characters.c \
	$(ROOT)/core/src/net.c \
	$(ROOT)/core/src/ranking.c \
	$(ROOT)/core/src/arenas.c \
	$(ROOT)/core/src/briefing.c \
	$(ROOT)/core/src/crowd.c \
	$(ROOT)/core/src/glass.c \
	$(ROOT)/core/src/replay.c \
	$(ROOT)/core/src/tournament.c \
	$(ROOT)/core/src/noc.c \
	$(ROOT)/core/src/stands.c \
	$(ROOT)/core/src/drinks.c \
	$(ROOT)/core/src/faces.c \
	$(ROOT)/core/src/board.c \
	$(ROOT)/core/src/nibbles.c \
	$(ROOT)/core/src/nibbles_textes.c \
	$(ROOT)/core/src/commentateur.c \
	$(ROOT)/core/src/succes.c \
	$(ROOT)/core/src/joual.c \
	$(ROOT)/core/src/nibbles_guides.c \
	$(ROOT)/core/src/player_rig.c \
	$(ROOT)/core/src/flags.c \
	$(ROOT)/core/src/flags_atlas.c

CFLAGS := -std=c11 -O2 -Wall -Wextra -Wno-unused-parameter -I$(ROOT)/core/include -I$(ROOT)/core/src -I$(LINUX)/src -I$(ROOT)/shared/audio $(SDL_CFLAGS)
LDFLAGS := $(SDL_LIBS) $(GL_LIBS) -lz

CORE_OBJS := $(patsubst $(ROOT)/core/src/%.c,$(BUILD)/core/%.o,$(CORE_SRCS))
CLIP_OBJ := $(BUILD)/pg_clip.o $(BUILD)/pg_sfx.o $(BUILD)/pg_audio_fs.o $(BUILD)/pg_limiter.o

.PHONY: all pong3d nibbles3d icons clean

all: pong3d

pong3d: $(BUILD)/pong3d

nibbles3d: $(BUILD)/nibbles3d

icons:
	python3 $(LINUX)/tools/make-icons.py

$(BUILD)/core/%.o: $(ROOT)/core/src/%.c
	@mkdir -p $(BUILD)/core
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/table_flags.o: $(LINUX)/src/table_flags.c $(LINUX)/src/table_flags.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/font_atlas.o: $(LINUX)/src/font_atlas.c $(LINUX)/src/font_atlas.h $(LINUX)/src/stb_truetype.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/renderer.o: $(LINUX)/src/renderer.c $(ROOT)/core/src/pg_visual_parity.h $(LINUX)/src/renderer.h $(LINUX)/src/table_flags.h $(LINUX)/src/font_atlas.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/main.o: $(LINUX)/src/main.c $(LINUX)/src/atomic_save.h $(LINUX)/src/pad_input.h $(ROOT)/core/src/pg_pad_players.h $(LINUX)/src/keys.h $(LINUX)/src/renderer.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

# Bibliothèques NVIDIA PhysX 5 précompilées (mode processeur). Pas de CMake au build.
PHYSX_ROOT := $(LINUX)/third_party/physx
PHYSX_LIB := $(PHYSX_ROOT)/lib
PHYSX_LIBS := $(PHYSX_LIB)/libPhysX_static_64.a $(PHYSX_LIB)/libPhysXExtensions_static_64.a \
	$(PHYSX_LIB)/libPhysXCommon_static_64.a $(PHYSX_LIB)/libPhysXFoundation_static_64.a \
	$(PHYSX_LIB)/libPhysXPvdSDK_static_64.a

$(BUILD)/physx_ball.o: $(ROOT)/core/src/physx_ball.cpp
	@mkdir -p $(BUILD)
	$(CXX) -std=c++17 -O2 -DPG_HAS_PHYSX -I$(ROOT)/core/include -I$(ROOT)/core/src -I$(PHYSX_ROOT)/include -c $< -o $@

$(BUILD)/core/physics_physx.o: $(ROOT)/core/src/physics.c
	@mkdir -p $(BUILD)/core
	$(CC) $(CFLAGS) -DPG_HAS_PHYSX -c $< -o $@

$(BUILD)/pg_clip.o: $(ROOT)/shared/audio/pg_clip.c $(ROOT)/shared/audio/pg_clip.h $(ROOT)/shared/audio/pg_audio_fs.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/pg_sfx.o: $(ROOT)/shared/audio/pg_sfx.c $(ROOT)/shared/audio/pg_sfx.h $(ROOT)/shared/audio/pg_audio_fs.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/pg_audio_fs.o: $(ROOT)/shared/audio/pg_audio_fs.c $(ROOT)/shared/audio/pg_audio_fs.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/pg_limiter.o: $(ROOT)/shared/audio/pg_limiter.c $(ROOT)/shared/audio/pg_limiter.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/pong3d: $(CORE_OBJS) $(CLIP_OBJ) $(BUILD)/table_flags.o $(BUILD)/font_atlas.o $(BUILD)/renderer.o $(BUILD)/main.o $(BUILD)/physx_ball.o $(BUILD)/core/physics_physx.o $(PHYSX_LIBS)
	@test -f $(PHYSX_LIB)/libPhysX_static_64.a || { echo "PhysX absent : linux/third_party/physx/lib" >&2; exit 1; }
	$(CXX) -o $@ $(filter-out $(BUILD)/core/physics.o,$(CORE_OBJS)) $(CLIP_OBJ) $(BUILD)/table_flags.o $(BUILD)/font_atlas.o $(BUILD)/renderer.o $(BUILD)/main.o $(BUILD)/core/physics_physx.o $(BUILD)/physx_ball.o $(PHYSX_LIBS) $(LDFLAGS) -lm
	@echo "Pong 3D Linux : $@ (NVIDIA PhysX)"

$(BUILD)/nibbles_main.o: $(LINUX)/src/nibbles_main.c $(LINUX)/src/keys.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/nibbles3d: $(CORE_OBJS) $(CLIP_OBJ) $(BUILD)/nibbles_main.o
	$(CC) -o $@ $^ $(LDFLAGS)
	@echo "Nibbles 3D Linux : $@"

clean:
	rm -rf $(BUILD)
