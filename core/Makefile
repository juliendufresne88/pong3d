CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O1 -g -Iinclude -fno-omit-frame-pointer -fsanitize=address,undefined
LDFLAGS ?= -fsanitize=address,undefined -lm -pthread

SRCS = src/game.c src/scene.c src/paddles.c src/ball.c src/intro.c src/physics.c src/ai.c src/menu.c src/font.c src/math3d.c src/mesh.c src/audio.c src/settings.c src/world.c src/pad.c src/characters.c src/net.c src/ranking.c src/arenas.c src/briefing.c src/tournament.c src/noc.c src/crowd.c src/glass.c src/replay.c src/stands.c src/drinks.c src/faces.c src/board.c src/nibbles.c src/nibbles_textes.c src/commentateur.c src/succes.c src/joual.c src/nibbles_guides.c src/player_rig.c

.PHONY: test test-nibbles clean crowd-render

# Rendu hors-ligne du bus foule (WAV + mesures). Pas dans `make test`.
crowd-render: build/crowd_harness
	mkdir -p build/crowd-wav
	./build/crowd_harness build/crowd-wav
	python3 tools/crowd_analyze.py build/crowd-wav

build/crowd_harness: tools/crowd_harness.c tools/crowd_analyze.py $(SRCS) include/pong3d.h src/internal.h
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -Iinclude -Isrc -o $@ tools/crowd_harness.c $(SRCS) -lm -pthread

test: build/test_core build/test_nibbles build/test_creatif
	./build/test_core
	./build/test_nibbles
	./build/test_creatif

build/test_core: tests/test_core.c $(SRCS) include/pong3d.h include/pg_nibbles_guides.h include/pg_player_rig.h include/pg_succes.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_core.c $(SRCS) $(LDFLAGS)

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
