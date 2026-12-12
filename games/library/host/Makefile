MAIN = ../main
PIX8 = ../../common/components/pix8
CC   = cc
CFLAGS = -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
         -fsanitize=address,undefined -fno-omit-frame-pointer \
         -I$(MAIN) -I$(PIX8)/include -I.

SRCS = sim.c plat_host.c png.c $(MAIN)/lib.c $(MAIN)/draw.c $(MAIN)/gfx.c $(PIX8)/pixfont.c

all: lib-sim

lib-sim: $(SRCS) $(wildcard $(MAIN)/*.h) png.h
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: lib-sim
	mkdir -p out
	./lib-sim scen/01_cartridge_library.txt

clean:
	rm -f lib-sim
	rm -rf out
