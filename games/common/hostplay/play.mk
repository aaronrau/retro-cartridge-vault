# Shared Makefile fragment for playable SDL2 watch hosts.
# Include from games/.../host/Makefile after defining MAIN / PIX8 / CFLAGS / GAME (or SRCS).
#
# Expected from caller:
#   PLAY_BIN   - output binary name (e.g. mv-play)
#   PLAY_SRCS  - sources for the play binary (play.c + plat_host + game objects; NOT sim.c)
#   CFLAGS     - compiler flags (may already include -I paths)
# Optional:
#   MAIN       - ../main (adds -I$(MAIN))
#   PIX8       - path to pix8 component (adds -I$(PIX8)/include)
#   HOSTPLAY   - override path to games/common/hostplay

HOSTPLAY ?= ../../../common/hostplay
ifeq ($(wildcard $(HOSTPLAY)/watch_view.c),)
  HOSTPLAY := ../../common/hostplay
endif

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null)
SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null)
ifeq ($(SDL_LIBS),)
  SDL_CFLAGS := -I/opt/homebrew/include -I/opt/homebrew/include/SDL2 -D_THREAD_SAFE
  SDL_LIBS   := -L/opt/homebrew/lib -lSDL2
endif
# Drop SDL2main so our main() is the real entry (avoids Cocoa SDLmain hang).
SDL_LIBS := $(filter-out -lSDL2main,$(SDL_LIBS))

# Interactive play binaries: strip ASan/UBSan (SDL2-compat + sanitizers hang at
# process start on macOS). Scenario *-sim targets keep their sanitizer flags.
# Note: keep the sanitizer flag in a var so the comma is not a make-function arg sep.
PLAY_SAN_FLAG := -fsanitize=address,undefined
PLAY_BASE_CFLAGS := $(filter-out $(PLAY_SAN_FLAG),$(CFLAGS))
PLAY_BASE_CFLAGS := $(filter-out -fsanitize=address,$(PLAY_BASE_CFLAGS))
PLAY_BASE_CFLAGS := $(filter-out -fsanitize=undefined,$(PLAY_BASE_CFLAGS))
PLAY_CFLAGS := $(PLAY_BASE_CFLAGS) $(SDL_CFLAGS) -DSDL_MAIN_HANDLED -I$(HOSTPLAY) -I.
ifdef MAIN
  PLAY_CFLAGS += -I$(MAIN)
endif
ifdef PIX8
  PLAY_CFLAGS += -I$(PIX8)/include
endif

PLAY_LIBS := -lm $(SDL_LIBS)

.PHONY: play
play: $(PLAY_BIN)

$(PLAY_BIN): $(PLAY_SRCS) $(HOSTPLAY)/watch_view.c $(HOSTPLAY)/watch_view.h
	$(CC) $(PLAY_CFLAGS) -o $@ $(PLAY_SRCS) $(HOSTPLAY)/watch_view.c $(PLAY_LIBS)
