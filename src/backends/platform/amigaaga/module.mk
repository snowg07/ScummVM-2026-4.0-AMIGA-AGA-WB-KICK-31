MODULE := backends/platform/amigaaga

MODULE_OBJS := \
	osystem_amigaaga.o \
	amigaaga-timer.o \
	amigaaga-profiler.o \
	amigaaga-dlmalloc.o \
	amigaaga-mathfix.o \
	amigaaga-gamedefaults.o \
	amigaaga-string.o

# We don't use rules.mk but rather manually update OBJS and MODULE_DIRS.
MODULE_OBJS := $(addprefix $(MODULE)/, $(MODULE_OBJS))
OBJS := $(MODULE_OBJS) $(OBJS)
MODULE_DIRS += $(sort $(dir $(MODULE_OBJS)))
