CC = cc
CFLAGS = -O2 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers \
         -fsanitize=address,undefined -fno-omit-frame-pointer \
         -I../main -I.
SRCS = sim.c plat_host.c png.c ../main/render3d.c ../main/scenes.c ../main/draw.c ../main/game.c

gd-sim: $(SRCS)
	$(CC) $(CFLAGS) -o $@ $(SRCS) -lm

test: gd-sim
	@mkdir -p out
	@rm -f save.bin
	./gd-sim scen/01_3d_showcase.txt

clean:
	rm -f gd-sim save.bin

.PHONY: test clean
