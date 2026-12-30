# make         build/gamebox.bin
# make check   run the screen and game code on the PC
# make backup  save the badge's current firmware (badge in DFU mode)
# make flash   write gamebox.bin (badge in DFU mode)
CROSS ?= arm-none-eabi-
HAL := Drivers/hal
DEV := Drivers/device
CMSIS := Drivers/core/CMSIS/Core/Include

SRC := main.c badge.c lcd.c maze.c bunny.c blackjack.c moon.c room.c pause.c save.c selftest.c ui.c \
  $(addprefix ../Core/Src/,gpio.c gpdma.c icache.c spi.c i2c.c environ.c imu.c led.c stm32h5xx_hal_msp.c system_stm32h5xx.c) \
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
	cc -std=gnu11 -O2 -Wall -Wextra -g -Itest -I../Core/Inc test/test_games.c test/test_bunny.c test/test_blackjack.c test/test_moon.c test/test_room.c pause.c save.c selftest.c lcd.c ui.c -o build/test_games -lm
	build/test_games

# Refuses to overwrite an existing backup.
backup:
	test ! -e stock-backup.bin
	dfu-util -d 0483:df11 -a 0 -s 0x08000000:0x200000 -U stock-backup.bin
flash: build/gamebox.bin
	dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D $<
clean:
	rm -rf build
.PHONY: drivers check backup flash clean
-include $(OBJ:.o=.d)
