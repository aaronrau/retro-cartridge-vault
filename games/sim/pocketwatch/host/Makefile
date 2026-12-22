CC = cc
CFLAGS = -O2 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
         -fsanitize=address,undefined -fno-omit-frame-pointer \
         -I../main -I.
SRCS = sim.c plat_host.c png.c ../main/clock_astro.c ../main/render3d.c ../main/draw.c ../main/game.c

pw-sim: $(SRCS)
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: pw-sim
	@mkdir -p out
	@rm -f pw-play save.bin
	./pw-sim scen/01_pocketwatch.txt

clean:
	rm -f pw-sim pw-play save.bin


# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := pw-play
PLAY_SRCS := play.c plat_host.c ../main/clock_astro.c ../main/render3d.c ../main/draw.c ../main/game.c
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk

.PHONY: play test clean
