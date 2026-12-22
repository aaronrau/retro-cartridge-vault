# PC simulator for GigaWatt: runs single-player & 2-board BLE multiplayer scenarios with ASan/UBSan.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/level.c $(MAIN)/play.c $(MAIN)/mp.c $(MAIN)/help.c $(MAIN)/draw.c $(MAIN)/gfx.c $(PIX8)/pixfont.c

all: gw-sim

gw-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: gw-sim
	mkdir -p out
	./gw-sim scen/01_gameplay.txt
	./gw-sim scen/02_multiplayer.txt

clean:
	rm -f gw-play gw-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := gw-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
