MAIN    = ../main
PIX8    = ../../common/components/pix8
CARTLIB = ../../common/components/cartlib
CC      = cc
CFLAGS  = -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer \
          -I$(MAIN) -I$(PIX8)/include -I$(CARTLIB)/include -I.

COMMON_SRCS = $(MAIN)/lib.c $(MAIN)/draw.c $(MAIN)/park_draw.c $(MAIN)/park_world.c \
              $(MAIN)/park_link.c $(MAIN)/gfx.c \
              $(PIX8)/pixfont.c $(CARTLIB)/cart_avatar.c $(CARTLIB)/cart_parkcode.c \
              $(CARTLIB)/cart_voice_codec.c

SRCS = sim.c plat_host.c png.c $(COMMON_SRCS)

all: lib-sim

lib-sim: $(SRCS) $(wildcard $(MAIN)/*.h) $(wildcard $(CARTLIB)/include/*.h) png.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: lib-sim
	mkdir -p out
	./lib-sim scen/01_cartridge_library.txt

clean:
	rm -f lib-play lib-sim
	rm -rf out

# Playable SDL2 watch window (see games/common/hostplay/)
PLAY_BIN  := lib-play
PLAY_SRCS := play.c plat_host.c $(COMMON_SRCS)
HOSTPLAY  := ../../common/hostplay
include $(HOSTPLAY)/play.mk
