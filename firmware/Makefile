# Plain arm-none-eabi-gcc build, equivalent to the PlatformIO env.
# PlatformIO (VS Code) is the primary build; this is for CI / command line.
#
# Needs the STM32CubeF1 HAL. By default the copy PlatformIO downloads is used;
# point CUBE at an STM32CubeF1 checkout otherwise:
#   make CUBE=/path/to/STM32CubeF1
#
#   make            -> build/firmware.elf, .bin, OpenXPA125B.xgf (if key present)
#   make clean

CROSS  ?= arm-none-eabi-
CC      = $(CROSS)gcc
OBJCOPY = $(CROSS)objcopy
SIZE    = $(CROSS)size
PYTHON ?= python3
CUBE   ?= $(HOME)/.platformio/packages/framework-stm32cubef1
KEY    ?= ../keys/AES-256.key

HAL_DIR  = $(CUBE)/Drivers/STM32F1xx_HAL_Driver
HAL_MODS = hal hal_rcc hal_rcc_ex hal_gpio hal_gpio_ex hal_cortex hal_dma hal_flash \
           hal_flash_ex hal_pwr hal_adc hal_adc_ex hal_dac hal_dac_ex hal_uart hal_spi hal_tim hal_tim_ex

BUILD = build
SRC   = $(wildcard src/*.c)
OBJ   = $(SRC:src/%.c=$(BUILD)/%.o) $(HAL_MODS:%=$(BUILD)/hal/stm32f1xx_%.o)

DEFS    = -DUSE_HAL_DRIVER -DSTM32F103xE
INC     = -Iinclude -I$(HAL_DIR)/Inc -I$(CUBE)/Drivers/CMSIS/Device/ST/STM32F1xx/Include \
          -I$(CUBE)/Drivers/CMSIS/Include
CFLAGS  = -mcpu=cortex-m3 -mthumb -Os -g3 -std=gnu11 -ffunction-sections -fdata-sections \
          $(DEFS) $(INC)
WARN    = -Wall -Wextra -Wno-unused-parameter
LDFLAGS = -mcpu=cortex-m3 -mthumb -T ld/xpa125b_app.ld -nostartfiles \
          --specs=nano.specs --specs=nosys.specs \
          -Wl,--gc-sections -Wl,-Map,$(BUILD)/firmware.map

all: $(BUILD)/OpenXPA125B.xgf

$(BUILD)/%.o: src/%.c include/*.h | $(BUILD)
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@

$(BUILD)/hal/%.o: $(HAL_DIR)/Src/%.c include/stm32f1xx_hal_conf.h | $(BUILD)
	@mkdir -p $(BUILD)/hal
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/firmware.elf: $(OBJ) ld/xpa125b_app.ld
	$(CC) $(LDFLAGS) $(OBJ) -o $@
	$(SIZE) $@

$(BUILD)/firmware.bin: $(BUILD)/firmware.elf
	$(OBJCOPY) -O binary $< $@

$(BUILD)/OpenXPA125B.xgf: $(BUILD)/firmware.bin
	@if [ -f "$(KEY)" ]; then \
	  $(PYTHON) ../tools/xgf_tool.py --key "$(KEY)" --force encrypt $< $@; \
	else echo "WARNING: $(KEY) missing, .xgf not built"; fi

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
