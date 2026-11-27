# Installed under upstream ports/microos by the outer Makefile.
include ../../py/mkenv.mk
CROSS_COMPILE ?= aarch64-linux-gnu-
QSTR_DEFS = qstrdefsport.h
MICROPY_ROM_TEXT_COMPRESSION = 0
include $(TOP)/py/py.mk
CFLAGS += -I. -I$(TOP) -I$(BUILD) -I$(BOARD_DIR)/include
CFLAGS += -std=gnu11 -Os -DNDEBUG -mcpu=cortex-a53 -mstrict-align -ffreestanding -fno-builtin -fno-stack-protector -fno-pie -fno-pic -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections
SRC_C = engine.c python_worker.c shared/runtime/gchelper_generic.c shared/runtime/stdout_helpers.c shared/libc/printf.c shared/libc/string0.c
SRC_QSTR += engine.c
OBJ += $(PY_CORE_O) $(addprefix $(BUILD)/,$(SRC_C:.c=.o))
all: $(BUILD)/python_worker.elf
$(BUILD)/python_worker.elf: $(OBJ)
	$(CC) -nostdlib -static -no-pie -Wl,--gc-sections -Wl,--build-id=none -L$(BOARD_DIR)/lib -Wl,-T,microkit.ld -o $@ $^ -lmicrokit -lgcc
include $(TOP)/py/mkrules.mk
