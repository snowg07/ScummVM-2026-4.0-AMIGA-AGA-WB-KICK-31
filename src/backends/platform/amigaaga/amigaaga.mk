# Packaging for the classic AmigaOS 3.x AGA port

# libnix stack swapping: __stack is defined in osystem_amigaaga.cpp
LDFLAGS += -Wl,-u,___stkswap
# BeginIO() and friends
LIBS += -lamiga

# The build is optimised for size (-Os, see configure): code that runs per
# pixel, per sample or per frame is compiled for speed instead.
AMIGAAGA_HOT_OBJS := \
	backends/graphics/amigaaga/amigaaga-graphics.o \
	backends/graphics/amigaaga/amigaaga-c2p.o \
	backends/mixer/amigaaga/amigaaga-mixer.o \
	backends/platform/amigaaga/amigaaga-dlmalloc.o \
	backends/platform/amigaaga/amigaaga-string.o \
	audio/mixer.o \
	audio/mods/paula.o \
	audio/rate.o \
	audio/audiostream.o \
	audio/decoders/raw.o \
	graphics/surface.o \
	common/memorypool.o \
	engines/scumm/actor.o \
	engines/scumm/akos.o \
	engines/scumm/base-costume.o \
	engines/scumm/base-costume-optimised.o \
	engines/scumm/boxes.o \
	engines/scumm/camera.o \
	engines/scumm/charset.o \
	engines/scumm/costume.o \
	engines/scumm/gfx.o \
	engines/scumm/object.o \
	engines/scumm/palette.o \
	engines/scumm/resource.o \
	engines/scumm/script.o \
	engines/scumm/script_v5.o \
	engines/scumm/script_v6.o \
	engines/scumm/scumm.o \
	engines/scumm/nut_renderer.o \
	engines/scumm/imuse_digi/dimuse_codecs.o \
	engines/scumm/imuse_digi/dimuse_dispatch.o \
	engines/scumm/imuse_digi/dimuse_internalmixer.o \
	engines/scumm/imuse_digi/dimuse_waveout.o \
	engines/scumm/smush/codec1.o \
	engines/scumm/smush/codec20.o \
	engines/scumm/smush/codec37.o \
	engines/scumm/smush/codec47.o \
	engines/scumm/smush/smush_player.o
$(AMIGAAGA_HOT_OBJS): CXXFLAGS += -O2
.PHONY: amigaagadist

AGA_DIR := ScummVM-AGA

amigaagadist: $(EXECUTABLE)
	$(RM_REC) $(AGA_DIR)
	$(MKDIR) $(AGA_DIR)
	$(MKDIR) $(AGA_DIR)/saves
	$(MKDIR) $(AGA_DIR)/data
	$(CP) $(EXECUTABLE) $(AGA_DIR)/ScummVM
	$(STRIP) $(AGA_DIR)/ScummVM
	$(CP) $(DIST_FILES_DOCS) $(AGA_DIR)/
