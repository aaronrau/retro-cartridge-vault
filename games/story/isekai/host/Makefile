CC     = cc
CFLAGS = -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
         -fsanitize=address,undefined -fno-omit-frame-pointer \
         -I../main -I../../../common/components/pix8/include -I.

SRCS = sim.c plat_host.c png.c \
       ../main/game.c ../main/story.c ../main/play.c ../main/mp.c ../main/draw.c ../main/gfx.c ../main/art_data.c \
       ../../../common/components/pix8/pixfont.c

all: ik-sim

ik-sim: $(SRCS) ../main/game.h ../main/game_int.h ../main/gfx.h ../main/art_data.h ../main/plat.h ../main/story.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: ik-sim
	mkdir -p out
	./ik-sim -n -o out scen/01_ch1_and_ch2.txt
	./ik-sim -n -o out scen/02_ch3_and_boss.txt
	./ik-sim -n -o out scen/03_gags_and_modes.txt

clean:
	rm -f ik-play ik-sim out/*.png out/*.bin


# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := ik-play
PLAY_SRCS := play.c plat_host.c ../main/game.c ../main/story.c ../main/play.c ../main/mp.c ../main/draw.c ../main/gfx.c ../main/art_data.c ../../../common/components/pix8/pixfont.c
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk

.PHONY: play all test clean
