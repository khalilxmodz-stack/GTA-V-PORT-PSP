.DEFAULT_GOAL := all
TARGET = GTA5PORT
OBJS = src/main.o src/player.o src/animation.o src/render.o src/game.o src/game_audio.o
CFLAGS = -O2 -G0 -Wall -Wextra -std=c99 -Isrc
CXXFLAGS = $(CFLAGS)
ASFLAGS = $(CFLAGS)

PSPDEV ?= /usr/local/pspdev
PSPSDK ?= $(PSPDEV)/psp/sdk

BUILD_PRX = 1
PSP_FW_VERSION = 500
EXTRA_TARGETS = EBOOT.PBP
PSP_EBOOT_TITLE = GTA V PORT PSP - Driving And Combat
LIBS = -lpspaudio -lpspgum -lpspgu -lpspctrl -lpspdisplay -lpspkernel -lm

MODEL_HEADERS = src/generated_trevor.h src/generated_vehicle.h src/generated_npc.h src/generated_weapon.h
RUNTIME_HEADER = src/runtime_assets.h

src/generated_trevor.h: models/trevor_gta_5.glb tools/convert_glb.py
	python3 tools/convert_glb.py --input $< --output $@ --prefix trevor --max-texture 128 --triangle-ratio 0.40 --target-triangles 7000

src/generated_vehicle.h: models/albany_alpha.glb tools/convert_glb.py
	python3 tools/convert_glb.py --input $< --output $@ --prefix vehicle --max-texture 96 --triangle-ratio 0.40 --target-triangles 5000

src/generated_npc.h: models/npc.glb tools/convert_glb.py
	python3 tools/convert_glb.py --input $< --output $@ --prefix npc --max-texture 64 --triangle-ratio 0.35 --target-triangles 3000

src/generated_weapon.h: models/ak47.glb tools/convert_glb.py
	python3 tools/convert_glb.py --input $< --output $@ --prefix weapon --max-texture 64 --triangle-ratio 0.35 --target-triangles 600

$(RUNTIME_HEADER): models/skybox.jpeg models/ak-47.mp3 models/footsteps.mp3 tools/prepare_runtime_assets.py
	python3 tools/prepare_runtime_assets.py --skybox models/skybox.jpeg --gun models/ak-47.mp3 --footsteps models/footsteps.mp3 --output $@

src/render.o: $(MODEL_HEADERS) $(RUNTIME_HEADER)
src/animation.o: src/generated_trevor.h
src/game_audio.o: src/generated_trevor.h $(RUNTIME_HEADER)

include $(PSPSDK)/lib/build.mak
