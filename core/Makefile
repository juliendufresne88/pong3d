CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O1 -g -Iinclude -fno-omit-frame-pointer -fsanitize=address,undefined
LDFLAGS ?= -fsanitize=address,undefined -lm -pthread -lz

SRCS = src/game.c src/scene.c src/paddles.c src/ball.c src/intro.c src/physics.c src/ai.c src/menu.c src/font.c src/math3d.c src/mesh.c src/audio.c src/settings.c src/world.c src/pad.c src/characters.c src/net.c src/ranking.c src/arenas.c src/briefing.c src/tournament.c src/noc.c src/crowd.c src/glass.c src/replay.c src/stands.c src/drinks.c src/faces.c src/flags.c src/flags_atlas.c src/board.c

.PHONY: test clean crowd-render

# Rendu hors-ligne du bus foule (WAV + mesures). Pas dans `make test`.
crowd-render: build/crowd_harness
	mkdir -p build/crowd-wav
	./build/crowd_harness build/crowd-wav
	python3 tools/crowd_analyze.py build/crowd-wav

build/crowd_harness: tools/crowd_harness.c tools/crowd_analyze.py $(SRCS) include/pong3d.h src/internal.h
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc -o $@ tools/crowd_harness.c $(SRCS) -lm -pthread -lz

test: build/test_core
	./build/test_core

build/test_core: tests/test_core.c $(SRCS) include/pong3d.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_core.c $(SRCS) $(LDFLAGS)

clean:
	rm -rf build
