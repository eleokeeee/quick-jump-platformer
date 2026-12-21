CC ?= cc
CFLAGS ?= -O2
RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib 2>/dev/null)
RAYLIB_LIBS := $(shell pkg-config --libs raylib 2>/dev/null)
.PHONY: all run test check-raylib clean
all: game3
check-raylib:
	@pkg-config --atleast-version=5.5 raylib || { echo 'Install raylib 5.5+ and pkg-config. On Mac: brew install raylib pkg-config'; exit 1; }
game3: game3.c | check-raylib
	$(CC) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic $(RAYLIB_CFLAGS) game3.c $(RAYLIB_LIBS) -lm -o game3
run: game3
	./game3
tests/test_game: tests/test_game.c tests/raylib.h game3.c
	$(CC) $(CFLAGS) -std=c11 -Wall -Wextra -Wpedantic -Wno-unused-parameter -UNDEBUG -Itests tests/test_game.c -lm -o tests/test_game
test: tests/test_game
	./tests/test_game
clean:
	rm -f game3 tests/test_game
