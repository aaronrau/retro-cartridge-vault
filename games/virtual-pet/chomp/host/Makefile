# PC simulator for the Chomp game layer: runs scripted scenarios, prints what he says and
# writes frames as PNG so the pictures can be checked without the board.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
SRCS := sim.c plat_host.c png.c $(MAIN)/game.c $(MAIN)/games.c $(MAIN)/extras.c $(MAIN)/draw.c $(MAIN)/gfx.c \
        $(MAIN)/lines.c $(MAIN)/help.c $(PIX8)/pixfont.c

chomp-sim: $(SRCS) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ $(SRCS) -lm

clean:
	rm -f chomp-play chomp-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := chomp-play
PLAY_SRCS := play.c plat_host.c $(MAIN)/game.c $(MAIN)/games.c $(MAIN)/extras.c $(MAIN)/draw.c $(MAIN)/gfx.c $(MAIN)/lines.c $(MAIN)/help.c $(PIX8)/pixfont.c
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
