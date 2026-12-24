CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/mp.c $(MAIN)/draw.c $(PIX8)/pixfont.c

all: ac-sim

ac-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: ac-sim
	mkdir -p out
	./ac-sim scen/01_acecourt_showcase.txt

clean:
	rm -f acecourt-play ac-sim

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := acecourt-play
PLAY_SRCS := play.c plat_host.c $(GAME)
HOSTPLAY  := ../../../common/hostplay
include $(HOSTPLAY)/play.mk
