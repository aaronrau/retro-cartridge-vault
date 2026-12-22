# PC simulator for Warp Drift: runs 1P campaign & 2-board BLE Co-Op/Duel scenarios with ASan/UBSan.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/ships.c $(MAIN)/sector.c $(MAIN)/play.c $(MAIN)/mp.c $(MAIN)/draw.c $(MAIN)/gfx.c $(PIX8)/pixfont.c

all: wd-sim

wd-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: wd-sim
	mkdir -p out
	./wd-sim scen/01_campaign.txt
	./wd-sim scen/02_multiplayer.txt

clean:
	rm -f wd-play wd-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := wd-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
