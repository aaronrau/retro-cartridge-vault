CC ?= cc
MAIN := ../main
PIX8 := ../../../common/components/pix8
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer
GAME := $(MAIN)/game.c $(MAIN)/mp.c $(MAIN)/draw.c $(PIX8)/pixfont.c

all: bb-sim

bb-sim: sim.c plat_host.c png.c $(GAME) $(wildcard $(MAIN)/*.h)
	$(CC) $(CFLAGS) -I$(MAIN) -I$(PIX8)/include -I. -o $@ sim.c plat_host.c png.c $(GAME) -lm

test: bb-sim
	mkdir -p out
	./bb-sim scen/01_bombblitz_showcase.txt
	./bb-sim scen/02_mechanics_and_mp.txt

clean:
	rm -f bb-sim
