# Build GTAVI_CustomPatch standalone PS5 daemon (prospero-clang, ps5-payload-sdk)
ifeq ($(PS5_PAYLOAD_SDK),)
    ifneq ($(MAKECMDGOALS),clean)
        $(error PS5_PAYLOAD_SDK is undefined)
    endif
else
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
endif

TOOL_VERSION := 1.2.1
ELF := GTAVI_CustomPatch_v$(TOOL_VERSION).elf

CFLAGS := -Wall -Wextra -Werror -Os -I. -Icore -Ipatch -Iweb -Ivt -DCP_APP_VERSION=\"$(TOOL_VERSION)\"
LIBS := -lSceSystemService -lSceUserService

SRCS := main.c core/ps5_sys.c core/ptwalk.c patch/cp_config.c patch/cp_patches.c patch/cp_runtime.c patch/cp_watersun.c vt/vt_thread.c web/cp_web.c
OBJS := $(SRCS:.c=.o)

all: $(ELF)

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

$(ELF): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) $(LIBS) -o $@
	$(STRIP) --strip-unneeded $@ || true
	cp -f $@ ../$@

clean:
	rm -f $(OBJS) $(ELF) ../$(ELF)

.PHONY: all clean
