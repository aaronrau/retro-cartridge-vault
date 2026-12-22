CC ?= cc
MAIN := ../main
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/draw.c

all: pp-sim

pp-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: pp-sim
	mkdir -p out
	./pp-sim scen/01_cat_chase.txt

clean:
	rm -f paw-play pp-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := paw-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
