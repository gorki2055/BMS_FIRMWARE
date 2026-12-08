# BMS Firmware V3.0 Dual-Target Makefile

ARM_CC   ?= arm-none-eabi-gcc
HOST_CC  ?= gcc
CFLAGS   := -std=c11 -Wall -Wextra -Werror -Iinclude -Icmsis

SRCS := src/bms_ocv.c \
        src/bms_core.c \
        src/dvc1124_afe.c \
        src/bms_parallel.c \
        src/bms_can.c \
        src/bms_modbus.c \
        src/bms_storage.c \
        src/bms_hal.c

.PHONY: all host_test syntax_check clean

all: syntax_check host_test

syntax_check:
	$(HOST_CC) $(CFLAGS) -fsyntax-only src/main.c

host_test:
	$(HOST_CC) $(CFLAGS) -DHOST_TEST $(SRCS) tests/test_bms_v30.c -lm -o test_bms_v30
	./test_bms_v30

arm:
	$(ARM_CC) -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard $(CFLAGS) \
		-T n32g45x_flash.ld -Wl,--gc-sections \
		cmsis/startup_n32g45x.c $(SRCS) src/main.c -lm -o bms_v30.elf

clean:
	rm -f test_bms_v30 test_bms_v30.exe bms_v30.elf
