# PC simulator for Lamplight: runs scripted scenarios against the game layer and writes frames as
# PNG (and sound as WAV), so the Vale, the battles and the menus can be checked without the board.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/mp.c $(MAIN)/battle.c $(MAIN)/world.c $(MAIN)/data.c $(MAIN)/art.c $(MAIN)/draw.c \
        $(MAIN)/music.c $(MAIN)/help.c $(MAIN)/gfx.c $(PIX8)/pixfont.c

all: lamp-sim

lamp-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

clean:
	rm -f lamp-play lamp-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := lamp-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
