CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/engine3d.c $(MAIN)/meshes.c $(MAIN)/game.c $(MAIN)/draw.c $(PIX8)/pixfont.c

all: nw-sim

nw-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: nw-sim
	mkdir -p out
	./nw-sim scen/01_3d_showcase.txt

clean:
	rm -f nw-play nw-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := nw-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
