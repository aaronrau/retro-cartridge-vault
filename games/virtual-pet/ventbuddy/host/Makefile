CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/emo_dsp.c $(MAIN)/game.c $(MAIN)/draw.c $(PIX8)/pixfont.c

all: vb-sim

vb-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: vb-sim
	mkdir -p out
	rm -f vb-play save.bin
	./vb-sim scen/01_dsp_and_showcase.txt

clean:
	rm -f vb-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := vb-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
