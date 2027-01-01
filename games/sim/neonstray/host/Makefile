CC      = cc
CFLAGS  = -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
          -fsanitize=address,undefined -fno-omit-frame-pointer \
          -I../main -I../../../common/components/pix8/include -I.
SRCS    = sim.c plat_host.c png.c \
          ../main/gfx.c ../main/world.c ../main/cat_rig.c ../main/cat_ai.c \
          ../main/iso_draw.c ../main/game.c \
          ../../../common/components/pix8/pixfont.c

neonstray-sim: $(SRCS)
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: neonstray-sim
	mkdir -p out
	./neonstray-sim

clean:
	rm -rf neonstray-sim out

.PHONY: test clean
