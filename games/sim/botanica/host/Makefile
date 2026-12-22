CC      ?= gcc
CFLAGS  ?= -O2 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined -I../main
LDFLAGS ?= -fsanitize=address,undefined -lm -lz

SRCS = sim.c plat_host.c png.c ../main/engine3d.c ../main/botany.c ../main/game.c ../main/draw.c
BIN  = bt-sim

all: $(BIN)

$(BIN): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $(BIN) $(LDFLAGS)

test: $(BIN)
	./$(BIN) scen/01_botanica_showcase.txt

clean:
	rm -rf $(BIN) bt-play out save.bin


# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := bt-play
PLAY_SRCS := play.c plat_host.c ../main/engine3d.c ../main/botany.c ../main/game.c ../main/draw.c
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk

.PHONY: play all test clean
