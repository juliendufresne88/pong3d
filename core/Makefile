CC = gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O1 -g -Iinclude -fno-omit-frame-pointer -fsanitize=address,undefined
LDFLAGS ?= -fsanitize=address,undefined -lm -pthread

SRCS = src/game.c src/scene.c src/paddles.c src/ball.c src/intro.c src/physics.c src/ai.c src/menu.c src/font.c src/math3d.c src/mesh.c src/audio.c src/settings.c src/world.c src/pad.c src/characters.c src/net.c src/ranking.c src/arenas.c src/briefing.c src/tournament.c src/noc.c src/crowd.c src/glass.c src/replay.c src/nibbles.c

.PHONY: test test-nibbles clean

test: build/test_core
	./build/test_core

build/test_core: tests/test_core.c $(SRCS) include/pong3d.h include/pg_nibbles.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_core.c $(SRCS) $(LDFLAGS)

test-nibbles: build/test_nibbles
	./build/test_nibbles

build/test_nibbles: tests/test_nibbles.c src/nibbles.c include/pg_nibbles.h
	mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_nibbles.c src/nibbles.c $(LDFLAGS)

clean:
	rm -rf build
