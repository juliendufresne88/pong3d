CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O1 -g -Iinclude -fno-omit-frame-pointer -fsanitize=address,undefined
LDFLAGS ?= -fsanitize=address,undefined -lm -pthread -lz

SRCS = src/game.c src/scene.c src/paddles.c src/ball.c src/intro.c src/physics.c src/ai.c src/menu.c src/font.c src/math3d.c src/mesh.c src/audio.c src/settings.c src/world.c src/pad.c src/characters.c src/net.c src/ranking.c src/arenas.c src/briefing.c src/tournament.c src/noc.c src/crowd.c src/glass.c src/replay.c src/stands.c src/drinks.c src/faces.c src/board.c src/nibbles.c src/nibbles_textes.c src/commentateur.c src/succes.c src/joual.c src/nibbles_guides.c src/player_rig.c src/flags.c src/flags_atlas.c

.PHONY: test test-nibbles clean crowd-render

# Rendu hors-ligne du bus foule (WAV + mesures). Pas dans `make test`.
crowd-render: build/crowd_harness
	mkdir -p build/crowd-wav
	./build/crowd_harness build/crowd-wav
	python3 tools/crowd_analyze.py build/crowd-wav

build/crowd_harness: tools/crowd_harness.c tools/crowd_analyze.py $(SRCS) include/pong3d.h src/internal.h
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc -o $@ tools/crowd_harness.c $(SRCS) -lm -pthread -lz

PHYSX_ROOT := ../linux/third_party/physx
PHYSX_LIB := $(PHYSX_ROOT)/lib
PHYSX_LIBS := $(PHYSX_LIB)/libPhysX_static_64.a $(PHYSX_LIB)/libPhysXExtensions_static_64.a \
	$(PHYSX_LIB)/libPhysXCommon_static_64.a $(PHYSX_LIB)/libPhysXFoundation_static_64.a \
	$(PHYSX_LIB)/libPhysXPvdSDK_static_64.a
PHYSX_SRCS := $(filter-out src/physics.c,$(SRCS))

test: build/test_core build/test_nibbles build/test_creatif build/test_atomic_save
	./build/test_atomic_save
	./build/test_core
	./build/test_nibbles
	./build/test_creatif
ifeq ($(shell uname -s),Linux)
ifneq ($(wildcard $(PHYSX_LIB)/libPhysX_static_64.a),)
	$(MAKE) build/test_corner_physx
	./build/test_corner_physx
endif
endif

build/test_core: tests/test_core.c src/pg_visual_parity.h $(SRCS) include/pong3d.h include/pg_nibbles_guides.h include/pg_player_rig.h include/pg_succes.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_core.c $(SRCS) $(LDFLAGS)

# Parité coin C / PhysX : binaire séparé pour ne pas changer le chemin C de test_core.
build/test_corner_physx: tests/test_corner_physx.c $(SRCS) include/pong3d.h
	mkdir -p build
	$(CC) $(CFLAGS) -DPG_HAS_PHYSX -c src/physics.c -o build/physics_physx.o
	g++ -std=c++17 -O1 -g -DPG_HAS_PHYSX -Iinclude -Isrc -I$(PHYSX_ROOT)/include -c src/physx_ball.cpp -o build/physx_ball.o
	$(CC) $(CFLAGS) -DPG_HAS_PHYSX -o $@ tests/test_corner_physx.c $(PHYSX_SRCS) build/physics_physx.o build/physx_ball.o $(PHYSX_LIBS) $(LDFLAGS) -ldl -lstdc++

test-nibbles: build/test_nibbles
	./build/test_nibbles

build/test_nibbles: tests/test_nibbles.c $(SRCS) include/pg_nibbles.h include/pg_nibbles_guides.h include/pong3d.h include/pg_joual.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_nibbles.c $(SRCS) $(LDFLAGS)

build/test_creatif: tests/test_creatif.c $(SRCS) include/pong3d.h include/pg_nibbles.h include/pg_commentateur.h include/pg_succes.h include/pg_joual.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_creatif.c $(SRCS) $(LDFLAGS)

clean:
	rm -rf build

# Sauvegarde atomique POSIX (Linux ; aussi exécutée par la CI macOS).
build/test_atomic_save: ../linux/tests/test_atomic_save.c ../linux/src/atomic_save.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ ../linux/tests/test_atomic_save.c
