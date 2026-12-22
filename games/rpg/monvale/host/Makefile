# PC simulator for Monster Vale: runs scripted scenarios with ASan/UBSan and writes PNG contact sheets.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/mons.c $(MAIN)/world.c $(MAIN)/battle.c $(MAIN)/mp.c $(MAIN)/help.c \
        $(MAIN)/draw.c $(MAIN)/gfx.c $(MAIN)/mv_art_data.c $(PIX8)/pixfont.c

all: mv-sim

mv-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: mv-sim
	mkdir -p out
	./mv-sim scen/01_world_and_tame.txt
	./mv-sim scen/02_npc_and_levelup.txt
	./mv-sim scen/03_pvp_wager_battle.txt

clean:
	rm -f mv-play mv-sim
	rm -rf out/*.png out/*.bin

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := mv-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
