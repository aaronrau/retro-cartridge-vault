CC     = cc
CFLAGS = -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
         -fsanitize=address,undefined -fno-omit-frame-pointer \
         -I../main -I../../../common/components/pix8/include -I.

SRCS = sim.c plat_host.c png.c \
       ../main/game.c ../main/levels.c ../main/play.c ../main/mp.c ../main/draw.c ../main/gfx.c \
       ../../../common/components/pix8/pixfont.c

all: nh-sim

nh-sim: $(SRCS) ../main/game.h ../main/game_int.h ../main/gfx.h ../main/plat.h ../main/levels.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: nh-sim
	mkdir -p out
	./nh-sim -n -o out scen/01_campaign.txt
	./nh-sim -n -o out scen/02_security_puzzles.txt
	./nh-sim -n -o out scen/03_coop_and_shop.txt

clean:
	rm -f nh-play nh-sim out/*.png out/*.bin


# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := nh-play
PLAY_SRCS := play.c plat_host.c ../main/game.c ../main/levels.c ../main/play.c ../main/mp.c ../main/draw.c ../main/gfx.c ../../../common/components/pix8/pixfont.c
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk

.PHONY: play all test clean
