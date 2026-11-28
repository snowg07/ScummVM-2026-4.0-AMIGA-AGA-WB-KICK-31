MODULE := backends/platform/amigaaga

MODULE_OBJS := \
	osystem_amigaaga.o \
	amigaaga-timer.o \
	amigaaga-profiler.o \
	amigaaga-dlmalloc.o \
	amigaaga-mathfix.o \
	amigaaga-gamedefaults.o \
	amigaaga-string.o

# no rules.mk here, OBJS and MODULE_DIRS are updated by hand
MODULE_OBJS := $(addprefix $(MODULE)/, $(MODULE_OBJS))
OBJS := $(MODULE_OBJS) $(OBJS)
MODULE_DIRS += $(sort $(dir $(MODULE_OBJS)))
