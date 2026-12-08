PKG ?= pkg-config

TARGET = soulfu
SRC = source/soulfu.c
DEP = $(wildcard source/*.c source/*.h)
UNAME_S := $(shell uname -s)

ifeq ($(UNAME_S),Darwin)
# macOS (Apple Silicon or Intel): 64-bit build, libraries from Homebrew.
# Install them with: brew install pkg-config sdl2 sdl2_net libvorbis libogg jpeg-turbo
BREW_PREFIX := $(shell brew --prefix 2>/dev/null)
ifneq ($(BREW_PREFIX),)
export PKG_CONFIG_PATH := $(BREW_PREFIX)/lib/pkgconfig:$(BREW_PREFIX)/opt/jpeg-turbo/lib/pkgconfig:$(PKG_CONFIG_PATH)
endif
LIBS = sdl2 SDL2_net ogg libjpeg vorbis
LDLIBS = -lm $(shell $(PKG) --libs $(LIBS)) -framework OpenGL
FLAGS = $(shell $(PKG) --cflags $(LIBS)) -Wno-deprecated-declarations
else
LDLIBS = -lm $(shell $(PKG) --libs sdl2 SDL2_net ogg libjpeg vorbis gl)
FLAGS = -m32
endif

debug: all
debug: FLAGS += -g -DDEVTOOL
.PHONY: debug

release: all
release: FLAGS += -DSDF_PATH="\"/usr/share/soulfu/datafile.sdf\""
.PHONY: release

all: $(TARGET) data
.PHONY: all

$(TARGET): $(DEP)
	$(CC) $(FLAGS) -o $@ -Isource $(SRC) $(LDLIBS)

test:
	$(CC) -Isource -Wall -o tests/test_gamepad_logic tests/test_gamepad_logic.c
	./tests/test_gamepad_logic
.PHONY: test

include common.mk
