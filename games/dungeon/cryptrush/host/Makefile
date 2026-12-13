# PC simulator for Crypt Rush: runs 1P dungeon & 2-board BLE Co-Op scenarios with ASan/UBSan.
CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/loot.c $(MAIN)/dungeon.c $(MAIN)/play.c $(MAIN)/mp.c $(MAIN)/draw.c $(MAIN)/gfx.c $(PIX8)/pixfont.c

all: cr-sim

cr-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h) $(wildcard *.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: cr-sim
	mkdir -p out
	./cr-sim scen/01_dungeon.txt
	./cr-sim scen/02_coop_mp.txt

clean:
	rm -f cr-sim
