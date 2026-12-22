# PC simulator for Ring Road: runs scripted scenarios against the game layer and writes frames as
# PNG, so the city, the cars and the HUD can be checked without the board.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/mp.c $(MAIN)/help.c $(MAIN)/cars.c $(MAIN)/city.c $(MAIN)/draw.c $(MAIN)/gfx.c $(PIX8)/pixfont.c

all: rr-sim out/mapview

rr-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

out/mapview: mapview.c png.c $(MAIN)/city.c $(MAIN)/city.h
	@mkdir -p out
	$(CC) $(CFLAGS) -I$(MAIN) -o $@ mapview.c png.c $(MAIN)/city.c -lm

clean:
	rm -f rr-play rr-sim out/mapview

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := rr-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
