# make         build/gamebox.bin
# make check   run the screen and game code on the PC
# make gallery  refresh the pictures in GALLERY.md from the screenshots of the last make check (needs ImageMagick)
# make web-serve  build and serve the browser version at http://localhost:8000 (needs only podman)
# make web-phone  the same for phones in the same network, over HTTPS
# make web-deploy  check the browser version, then publish it on Cloudflare Pages
# make web     build/web, the same code for the browser
# make web-check  press random buttons in every game of the browser build
# make backup  save the badge's current firmware (badge in DFU mode)
# make flash   write gamebox.bin (badge in DFU mode)
CROSS ?= arm-none-eabi-
HAL := Drivers/hal
DEV := Drivers/device
CMSIS := Drivers/core/CMSIS/Core/Include

SRC := main.c badge.c lcd.c maze.c bunny.c blackjack.c moon.c hover.c owlwell.c aether.c patch.c patch_physics.c patch_rules.c room.c pause.c save.c selftest.c ui.c \
  $(addprefix ../Core/Src/,gpio.c gpdma.c icache.c spi.c i2c.c environ.c segment.c imu.c led.c stm32h5xx_hal_msp.c system_stm32h5xx.c) \
  $(addprefix $(HAL)/Src/stm32h5xx_hal,.c _adc.c _adc_ex.c _cortex.c _dma.c _dma_ex.c _flash.c _flash_ex.c _gpio.c _i2c.c _i2c_ex.c _icache.c _pwr.c _pwr_ex.c _rcc.c _rcc_ex.c _spi.c _spi_ex.c)
ASM := $(DEV)/Source/Templates/gcc/startup_stm32h563xx.s
LD := $(DEV)/Source/Templates/gcc/linker/STM32H563xx_FLASH.ld
OBJ := $(addprefix build/,$(notdir $(SRC:.c=.o) $(ASM:.s=.o)))
vpath %.c $(sort $(dir $(SRC)))

CPU := -mcpu=cortex-m33 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard
CFLAGS := $(CPU) -std=gnu11 -O2 -g -Wall -fno-math-errno -ffunction-sections -fdata-sections -MMD \
  -DSTM32H563xx -DUSE_HAL_DRIVER -Ishim -I. -I../Core/Inc -isystem $(HAL)/Inc -isystem $(DEV)/Include -isystem $(CMSIS)

build/gamebox.bin: build/gamebox.elf
	$(CROSS)objcopy -O binary $< $@
build/gamebox.elf: $(OBJ) build/flash.ld
	$(CROSS)gcc $(CPU) -Tbuild/flash.ld --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections $(OBJ) -lm -o $@
	$(CROSS)size $@
# ST's template allows 1 KB of stack, enforced by MSPLIM; use 16 KB like BSV2026.ioc.
build/flash.ld: $(LD) Makefile | build
	sed 's/^_Min_Stack_Size = 0x400;/_Min_Stack_Size = 0x4000;/' $< > $@
	grep -q '^_Min_Stack_Size = 0x4000;' $@
build/%.o: %.c Makefile | drivers build
	$(CROSS)gcc $(CFLAGS) -c $< -o $@
# Spelled out because make ignores vpath folders that do not exist yet, as before the first download.
build/%.o: $(HAL)/Src/%.c Makefile | drivers build
	$(CROSS)gcc $(CFLAGS) -c $< -o $@
$(filter $(HAL)/%,$(SRC)): | $(HAL)/Inc ;
build/%.o: $(dir $(ASM))%.s | drivers build
	$(CROSS)gcc $(CPU) -c $< -o $@
build:
	mkdir -p $@

# ST's sources are fetched, not committed (the repo ignores Drivers/).
drivers: $(HAL)/Inc $(DEV)/Include $(CMSIS)
$(HAL)/Inc:
	git clone --depth 1 https://github.com/STMicroelectronics/stm32h5xx-hal-driver $(HAL)
$(DEV)/Include $(ASM) $(LD) &:
	git clone --depth 1 https://github.com/STMicroelectronics/cmsis-device-h5 $(DEV)
$(CMSIS):
	git clone --depth 1 https://github.com/STMicroelectronics/cmsis-core Drivers/core

check: | build
	cc -std=gnu11 -O2 -Wall -Wextra -g -Itest -I../Core/Inc test/test_games.c test/test_bunny.c test/test_blackjack.c test/test_moon.c test/test_hover.c test/test_owlwell.c test/test_aether.c test/test_patch.c test/test_room.c test/panel.c patch_physics.c patch_rules.c pause.c save.c selftest.c lcd.c ui.c -o build/test_games -lm
	build/test_games

# GALLERY.md is the list: imgs/gallery/NAME.png is made from build/NAME.ppm.
gallery:
	mkdir -p imgs/gallery
	set -e; for name in $$(sed 's/](/\n/g' GALLERY.md | sed -n 's|^imgs/gallery/\([^)]*\)\.png).*|\1|p'); do magick build/$$name.ppm -strip imgs/gallery/$$name.png; done

# The browser build: web/web.c replaces badge.c, everything else is the firmware's code. char is unsigned, as on ARM.
WEB_OBJ := $(addprefix build/web-obj/,web.o panel.o $(patsubst %.c,%.o,$(filter-out main.c badge.c ../% $(HAL)/%,$(SRC))))
WEB_FILES := $(addprefix build/web/,index.html style.css badge.js tilt.js phone.js favicon.svg)
WEB_CFLAGS := -std=gnu11 -O2 -g -Wall -Wno-unknown-attributes -Wno-ignored-attributes -funsigned-char -fno-math-errno -MMD -Itest -I. -I../Core/Inc

web: build/web/gamebox.js build/web/LICENSES.txt $(WEB_FILES)
# Asyncify lets badge_frame() wait without freezing the page. The stack is as small as on the badge.
build/web/gamebox.js: $(WEB_OBJ) Makefile | build/web
	emcc -O2 --profiling-funcs -sASYNCIFY -sSTACK_SIZE=16384 -sSTACK_OVERFLOW_CHECK=2 -sENVIRONMENT=web,node $(WEB_OBJ) -o $@
build/web-obj/%.o: %.c Makefile | build/web-obj
	emcc $(WEB_CFLAGS) -c $< -o $@
build/web-obj/%.o: web/%.c Makefile | build/web-obj
	emcc $(WEB_CFLAGS) -c $< -o $@
build/web-obj/%.o: test/%.c Makefile | build/web-obj
	emcc $(WEB_CFLAGS) -c $< -o $@
# For the code inside gamebox.wasm and gamebox.js: ours, Emscripten and its C library, then the notice on top of the track data.
build/web/LICENSES.txt: ../LICENSE hover_rings.h Makefile | build/web
	tail -n +1 ../LICENSE $(EMSDK)/upstream/emscripten/LICENSE $(EMSDK)/upstream/emscripten/system/lib/libc/musl/COPYRIGHT > $@
	sed '/^$$/q' hover_rings.h >> $@
$(WEB_FILES): build/web/%: web/% | build/web
	cp $< $@
build/web build/web-obj:
	mkdir -p $@
# Runs on the host; the compiler and the server are in the container. Reloading the page rebuilds.
WEB_RUN = podman run --rm $(1) --security-opt label=disable -v "$(realpath ..)":/w -w /w/gamebox docker.io/emscripten/emsdk:7.0.5 $(2)
web-serve:
	$(call WEB_RUN,-it --init -p 127.0.0.1:8000:8000,python3 web/serve.py http://localhost:8000)
web-phone: # open to the whole network; the address is the one this computer reaches the internet from
	$(call WEB_RUN,-it --init -p 8443:8000,python3 web/serve.py https://$$(ip -4 route get 1.1.1.1 | sed -n 's/.* src \([^ ]*\).*/\1/p'):8443)
# Not the project of the older simulator, bsides-vilnius-badge2026: that one has a game that exists only there.
PAGES_PROJECT ?= bsides-vilnius-badge2026
web-deploy:
	$(call WEB_RUN,,make -j8 web-check)
	cd build && npx --yes wrangler@4 pages deploy web --project-name $(PAGES_PROJECT) --branch main --commit-dirty=true
web-check: web
	cd web && node check.js

# Refuses to overwrite an existing backup.
backup:
	test ! -e stock-backup.bin
	dfu-util -d 0483:df11 -a 0 -s 0x08000000:0x200000 -U stock-backup.bin
flash: build/gamebox.bin
	dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D $<
clean:
	rm -rf build
.PHONY: drivers check gallery web web-serve web-phone web-deploy web-check backup flash clean
-include $(OBJ:.o=.d) $(WEB_OBJ:.o=.d)
