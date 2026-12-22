.DEFAULT_GOAL := all
TARGET = GTA5PORT
OBJS = src/main.o src/player.o src/animation.o src/render.o src/world.o
CFLAGS = -O2 -G0 -Wall -Wextra -std=c99 -Isrc
CXXFLAGS = $(CFLAGS)
ASFLAGS = $(CFLAGS)

PSPDEV ?= /usr/local/pspdev
PSPSDK ?= $(PSPDEV)/psp/sdk

BUILD_PRX = 1
PSP_FW_VERSION = 500
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = GTA V PORT PSP - Trevor Animation Test
LIBS = -lpspgum -lpspgu -lpspctrl -lpspdisplay -lpspkernel -lm

MODEL_HEADER = src/generated_model.h

$(MODEL_HEADER): models/trevor_gta_5.glb tools/convert_glb.py
	python3 tools/convert_glb.py --input models/trevor_gta_5.glb --output $(MODEL_HEADER) --max-texture 128 --triangle-ratio 0.40 --target-triangles 8000

src/main.o src/render.o src/animation.o: $(MODEL_HEADER)

include $(PSPSDK)/lib/build.mak
