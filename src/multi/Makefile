TARGET = multi-raw
LIBRARIES = fx2 fx2isrs fx2usb
MODEL = medium
CFLAGS = --opt-code-size --xram-loc 0xe000
CODE_SIZE = 0x2000
XRAM_SIZE = 0x0200
SOURCES = main descriptors usb io lxio gamepad keyboard
VID = 0547
PID = 1002
LIBFX2 = ../../lib/libfx2/firmware/library
include $(LIBFX2)/fx2rules.mk

SDCCFLAGS += -I../piuio-lib -I../lxio -I../gamepad -I../keyboard

# Compile the same protocol and I/O sources used by the standalone targets.
build/io.rel: ../piuio-lib/io.c
build/lxio.rel: ../lxio/lxio.c
build/gamepad.rel: ../gamepad/gamepad.c
build/keyboard.rel: ../keyboard/keyboard.c
build/io.rel build/lxio.rel build/gamepad.rel build/keyboard.rel:
	@mkdir -p build
	$(SDCC) -MQ $@ -MMD -o $(@:.rel=.d) $<
	$(SDCC) -c -o $@ $<

build/descriptors.rel: ../lxio/lxio.h ../gamepad/gamepad.h ../keyboard/keyboard.h

all: multi.ihex
multi.ihex: $(TARGET).ihex check_image.py
	python3 check_image.py $< $@
flash: multi.ihex
	python3 ../../tools/flasher/flash.py multi.ihex
clean: clean-multi
clean-multi:
	rm -f multi.ihex
.PHONY: flash clean-multi
