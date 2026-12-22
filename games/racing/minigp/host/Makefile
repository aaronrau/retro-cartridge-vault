# PC simulator for Mini GP: runs scripted scenarios against the portable game layer with ASan/UBSan
# and writes contact-sheet PNGs so every kart, terrain course, item, HUD, and 2P flow can be verified.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/track.c $(MAIN)/race.c $(MAIN)/mp.c $(MAIN)/help.c $(MAIN)/draw.c $(MAIN)/gfx.c $(MAIN)/mg_art_data.c $(PIX8)/pixfont.c

all: mg-sim

mg-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

clean:
	rm -f mg-play mg-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := mg-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
