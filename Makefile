# Micro-OS v2.0-preview: seL4 Microkit 2.4.0 / QEMU AArch64 / VirtIO disk.
MICROKIT_SDK ?= ../microkit-sdk-2.4.0
BOARD := qemu_virt_aarch64
CONFIG := debug
BUILD := build
BOARD_DIR := $(MICROKIT_SDK)/board/$(BOARD)/$(CONFIG)
MICROKIT_TOOL := $(MICROKIT_SDK)/bin/microkit
HOST_CC := gcc
CC := aarch64-linux-gnu-gcc
LD := aarch64-linux-gnu-ld

CFLAGS := -std=gnu11 -O2 -mcpu=cortex-a53 -mstrict-align \
          -nostdlib -ffreestanding -fno-builtin -fno-stack-protector \
          -fno-pie -Wall -Wextra -Isrc -I$(BOARD_DIR)/include
LDFLAGS := -L$(BOARD_DIR)/lib
DISK_IMAGE := disk.img
DISK_SIZE := 32M

.PHONY: all check run clean test test-integration test-driver test-apps test-vm test-elf test-console test-compiler test-trusted disk reset-disk
all: $(BUILD)/loader.img

MP_TOP := third_party/micropython
MP_PORT := $(MP_TOP)/ports/microos
.PHONY: python-fetch python-build
python-fetch:
	@mkdir -p third_party
	@test -d $(MP_TOP)/.git || git clone --depth 1 --branch v1.26.1 https://github.com/micropython/micropython.git $(MP_TOP)
	@test "$$(git -C $(MP_TOP) describe --tags --exact-match)" = v1.26.1

python-build: $(BUILD)/python_worker.elf

$(BUILD)/python_worker.elf: $(wildcard ports/microos/*) src/python_worker.c src/python_protocol.h Makefile | $(BUILD)
	@test -f $(MP_TOP)/py/py.mk || { echo "Run make python-fetch first"; exit 1; }
	mkdir -p $(MP_PORT)
	cp ports/microos/* src/python_worker.c src/python_protocol.h $(MP_PORT)/
	$(MAKE) -C $(MP_PORT) BOARD_DIR=$(abspath $(BOARD_DIR)) BUILD=$(abspath $(BUILD)/micropython)
	cp $(BUILD)/micropython/python_worker.elf $@

$(BUILD):
	mkdir -p $@

$(BUILD)/mos_runtime.o: src/mos_runtime.c src/mos_runtime.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/memory.o: src/memory.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/uart_driver.o: src/uart_driver.c src/ring.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/terminal.o: src/terminal.c src/mld.h src/mcc.h src/python_protocol.h src/editor.h src/ring.h src/fs_protocol.h src/app_protocol.h src/elf_loader.h src/trusted_elf.h src/sdk_abi.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/filesystem.o: src/filesystem.c src/fs_protocol.h src/block_protocol.h src/sdk_fs.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/virtio_blk.o: src/virtio_blk.c src/block_protocol.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/app_manager.o: src/app_manager.c src/app_protocol.h src/app_utils.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/app_calc.o: src/app_calc.c src/app_protocol.h src/app_utils.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/app_counter.o: src/app_counter.c src/app_protocol.h src/app_utils.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/elf_loader.o: src/elf_loader.c src/elf_loader.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/console_service.o: src/console_service.c src/console_protocol.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/native_runner.o: src/native_runner.c src/app_protocol.h src/elf_loader.h src/console_protocol.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/script_vm.o: src/script_vm.c src/app_protocol.h src/app_utils.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/uart_driver.elf: $(BUILD)/uart_driver.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/mcc.o: src/mcc.c src/mcc.h src/mcc_template.h src/trusted_elf.h src/sdk_abi.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/mld.o: src/mld.c src/mld.h src/mld_template.h src/trusted_elf.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/terminal.elf: $(BUILD)/mld.o $(BUILD)/mcc.o $(BUILD)/terminal.o $(BUILD)/elf_loader.o $(BUILD)/trusted_elf.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/filesystem.elf: $(BUILD)/filesystem.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/virtio_blk.elf: $(BUILD)/virtio_blk.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/app_manager.elf: $(BUILD)/app_manager.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/app_calc.elf: $(BUILD)/app_calc.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/app_counter.elf: $(BUILD)/app_counter.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/script_vm.elf: $(BUILD)/script_vm.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/console_service.elf: $(BUILD)/console_service.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@
$(BUILD)/native_runner.elf: $(BUILD)/native_runner.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@

$(BUILD)/trusted_elf.o: src/trusted_elf.c src/trusted_elf.h src/sdk_abi.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/trusted_runner.o: src/trusted_runner.c src/trusted_elf.h src/sdk_abi.h src/sdk_fs.h src/app_protocol.h src/app_utils.h Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/trusted_runner.elf: $(BUILD)/trusted_runner.o $(BUILD)/trusted_elf.o $(BUILD)/memory.o $(BUILD)/mos_runtime.o
	$(LD) $(LDFLAGS) $^ -lmicrokit -Tmicrokit.ld -o $@

$(BUILD)/loader.img: $(BUILD)/uart_driver.elf $(BUILD)/terminal.elf \
                     $(BUILD)/filesystem.elf $(BUILD)/virtio_blk.elf \
                     $(BUILD)/app_manager.elf $(BUILD)/app_calc.elf \
                     $(BUILD)/app_counter.elf $(BUILD)/script_vm.elf $(BUILD)/native_runner.elf \
                     $(BUILD)/console_service.elf $(BUILD)/trusted_runner.elf $(BUILD)/python_worker.elf system.xml
	$(MICROKIT_TOOL) --board $(BOARD) --config $(CONFIG) \
		--search-path $(BUILD) -o $@ -r $(BUILD)/report.txt system.xml

check:
	@command -v $(CC) >/dev/null || { echo "Missing compiler $(CC)"; exit 1; }
	@command -v $(LD) >/dev/null || { echo "Missing linker $(LD)"; exit 1; }
	@command -v qemu-system-aarch64 >/dev/null || { echo "Missing qemu-system-aarch64"; exit 1; }
	@test -f $(MICROKIT_TOOL) || { echo "Missing Microkit tool at $(MICROKIT_TOOL)"; exit 1; }
	@test -f $(BOARD_DIR)/include/microkit.h || { echo "Missing microkit.h"; exit 1; }
	@echo "Toolchain and Microkit SDK paths look good."

# Preserve the same disk.img across make clean and rebuilds.
disk:
	@if [ ! -e $(DISK_IMAGE) ]; then python3 tools/microfs.py prepare "$(DISK_IMAGE)" || exit 1; else python3 tools/microfs.py check $(DISK_IMAGE) || exit 1; echo "Keeping existing $(DISK_IMAGE)"; fi

# This intentionally destroys all persisted files and directories.
reset-disk:
	@echo "WARNING: reset-disk permanently deletes $(DISK_IMAGE)"
	@rm -f $(DISK_IMAGE)
	@$(MAKE) disk

run: all disk
	qemu-system-aarch64 \
		-machine virt,virtualization=on \
		-global virtio-mmio.force-legacy=false \
		-cpu cortex-a53 \
		-nographic \
		-serial mon:stdio \
		-device loader,file=$(BUILD)/loader.img,addr=0x70000000,cpu-num=0 \
		-drive if=none,file=$(DISK_IMAGE),format=raw,id=disk0,cache=writethrough \
		-device virtio-blk-device,drive=disk0 \
		-m size=2G

clean:
	rm -rf $(BUILD)

# Host tests use a simulated disk + simulated notifications, not real MMIO.
test: test-runtime test-memory test-integration test-driver test-apps test-vm test-elf test-console test-trusted

# Optional: verify actual Clang output is inside the allowlist.
test-compiler:
	python3 tools/make_data_elf.py examples/store.c --value 9 > /dev/null
	python3 tools/make_abi_elf.py examples/log.c --value 9 > /dev/null
	python3 tools/make_multi_elf.py examples/multi.c --value 42 > /dev/null
	@echo "PASS: Clang generated accepted v0.9, v1.0 and v1.1 AArch64 code"

test-integration: mld-demo
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=fs_server_init -Dnotified=fs_server_notified \
		-Dfs_mailbox_vaddr=fs_server_mailbox_vaddr \
		-Dblock_mailbox_vaddr=fs_server_block_mailbox_vaddr \
		-c src/filesystem.c -o /tmp/micro-os-phase4-fs.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=terminal_init -Dnotified=terminal_notified \
		-c src/terminal.c -o /tmp/micro-os-phase4-terminal.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
        -Dinit=python_worker_init -Dnotified=python_worker_notified -Dpython_mailbox_vaddr=python_worker_mailbox_vaddr \
        -c src/python_worker.c -o /tmp/mos16-python-worker.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		tests/test_persistence.c src/mld.c src/mcc.c src/elf_loader.c src/trusted_elf.c /tmp/micro-os-phase4-fs.o /tmp/micro-os-phase4-terminal.o /tmp/mos16-python-worker.o \
		-o /tmp/micro-os-phase4-test
	/tmp/micro-os-phase4-test
	/tmp/micro-os-phase4-test --stress
	@rm -f /tmp/mos-v20-fresh.img
	python3 tools/microfs.py prepare /tmp/mos-v20-fresh.img
	/tmp/micro-os-phase4-test --fresh /tmp/mos-v20-fresh.img
	@rm -f /tmp/mos-v20-fresh.img
	python3 tests/test_microfs.py /tmp/mos13-migrated.img
	python3 tools/sdk_build.py examples/sdk_demo.c -o /tmp/mos19-demo.elf
	python3 tools/microfs.py import /tmp/mos13-migrated.img /tmp/mos19-demo.elf /apps/sdk-demo.elf
	python3 tools/sdk_build_v2.py examples/sdk_globals.c -o /tmp/mos191-import.elf
	python3 tools/microfs.py import /tmp/mos13-migrated.img /tmp/mos191-import.elf /apps/sdk-globals.elf
	python3 tools/sdk_build_v2.py examples/sdk_files.c -o /tmp/mos192-import.elf
	python3 tools/microfs.py import /tmp/mos13-migrated.img /tmp/mos192-import.elf /apps/sdk-files.elf
	/tmp/micro-os-phase4-test /tmp/mos13-migrated.img
	@rm -f /tmp/mos13-migrated.img
	@rm -f /tmp/micro-os-phase4-fs.o /tmp/micro-os-phase4-terminal.o /tmp/micro-os-phase4-test

# Host fake-MMIO unit test of the real VirtIO block driver.
test-driver:
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		tests/test_virtio.c src/virtio_blk.c -o /tmp/micro-os-phase4-driver-test
	/tmp/micro-os-phase4-driver-test
	@rm -f /tmp/micro-os-phase4-driver-test

# Five real production C files linked together with renamed PD entry points.
# The host harness simulates notification delivery and verifies shell output.
test-apps:
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=app_terminal_init -Dnotified=app_terminal_notified \
		-Dfs_mailbox_vaddr=apps_test_fs_mailbox_vaddr \
		-c src/terminal.c -o /tmp/micro-os5-term.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=manager_init -Dnotified=manager_notified \
		-Dapp_mailbox_vaddr=manager_app_mailbox_vaddr \
		-Dcalc_mailbox_vaddr=manager_calc_mailbox_vaddr \
		-Dcounter_mailbox_vaddr=manager_counter_mailbox_vaddr \
		-Dscript_mailbox_vaddr=manager_script_mailbox_vaddr \
		-Dnative_mailbox_vaddr=manager_native_mailbox_vaddr \
		-Dtrusted_mailbox_vaddr=manager_trusted_mailbox_vaddr \
		-c src/app_manager.c -o /tmp/micro-os5-manager.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=calc_init -Dnotified=calc_notified \
		-Dcalc_mailbox_vaddr=calc_worker_mailbox_vaddr \
		-c src/app_calc.c -o /tmp/micro-os5-calc.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=counter_init -Dnotified=counter_notified \
		-Dcounter_mailbox_vaddr=counter_worker_mailbox_vaddr \
		-c src/app_counter.c -o /tmp/micro-os5-counter.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=native_init -Dnotified=native_notified \
		-Dnative_mailbox_vaddr=native_worker_mailbox_vaddr \
        -Dnative_console_mailbox_vaddr=worker_console_mailbox_vaddr \
		-c src/native_runner.c -o /tmp/micro-os7-native.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=vm_init -Dnotified=vm_notified \
		-Dscript_mailbox_vaddr=vm_worker_mailbox_vaddr \
		-c src/script_vm.c -o /tmp/micro-os6-vm.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dinit=trusted_init -Dnotified=trusted_notified -Dtrusted_mailbox_vaddr=trusted_worker_mailbox_vaddr \
		-c src/trusted_runner.c -o /tmp/mos12-worker.o
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		-Dterminal_init=app_terminal_init -Dterminal_notified=app_terminal_notified \
		tests/test_apps.c src/mld.c src/mcc.c src/elf_loader.c src/trusted_elf.c /tmp/micro-os5-term.o /tmp/micro-os5-manager.o \
		/tmp/micro-os5-calc.o /tmp/micro-os5-counter.o /tmp/micro-os6-vm.o \
		/tmp/micro-os7-native.o /tmp/mos12-worker.o -o /tmp/micro-os5-apps-test
	/tmp/micro-os5-apps-test
	@rm -f /tmp/micro-os5-term.o /tmp/micro-os5-manager.o \
		/tmp/micro-os5-calc.o /tmp/micro-os5-counter.o /tmp/micro-os5-apps-test /tmp/micro-os6-vm.o /tmp/micro-os7-native.o /tmp/mos12-worker.o

# Standalone console service unit test using the actual production server.
test-console:
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		tests/test_console.c src/console_service.c -o /tmp/micro-os10-console-test
	/tmp/micro-os10-console-test
	@rm -f /tmp/micro-os10-console-test

test-vm:
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include \
		tests/test_vm.c src/script_vm.c -o /tmp/micro-os6-vm-test
	/tmp/micro-os6-vm-test
	@rm -f /tmp/micro-os6-vm-test

# Strict v0.7/v0.8 ELF validation with the real production parser.
test-elf:
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc \
		tests/test_elf.c src/elf_loader.c -o /tmp/micro-os7-elf-test
	/tmp/micro-os7-elf-test
	@rm -f /tmp/micro-os7-elf-test

test-trusted:
	python3 tools/make_trusted_elf.py examples/series.c --value 9 --output /tmp/mos12-series.elf >/dev/null
	$(HOST_CC) -std=gnu11 -O1 -g -Wall -Wextra -Werror -Isrc -Itests/include tests/test_trusted.c src/trusted_elf.c src/trusted_runner.c -o /tmp/mos12-trusted-test
	/tmp/mos12-trusted-test /tmp/mos12-series.elf
	python3 tools/sdk_build.py examples/sdk_demo.c -o /tmp/mos19-validate.elf
	/tmp/mos12-trusted-test /tmp/mos19-validate.elf
	@rm -f /tmp/mos12-series.elf /tmp/mos12-trusted-test

.PHONY: test-memory
test-memory:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -ffreestanding -fno-builtin -Dmemset=mos_test_memset -Dmemcpy=mos_test_memcpy -Dmemmove=mos_test_memmove -Dmemcmp=mos_test_memcmp -c src/memory.c -o /tmp/mos14-memory.o
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror tests/test_memory.c /tmp/mos14-memory.o -o /tmp/mos14-memory-test
	/tmp/mos14-memory-test
	@rm -f /tmp/mos14-memory.o /tmp/mos14-memory-test

.PHONY: test-runtime
test-runtime:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -Isrc tests/test_runtime.c src/mos_runtime.c -o /tmp/mos15-runtime-test
	/tmp/mos15-runtime-test
	@rm -f /tmp/mos15-runtime-test

.PHONY: test-editor
test: test-editor
test-editor:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -Isrc tests/test_editor17.c -o /tmp/mos17-editor-test
	/tmp/mos17-editor-test
	@rm -f /tmp/mos17-editor-test

.PHONY: test-mcc
test: test-mcc
test-mcc:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -shared -fPIC -Isrc src/mcc.c -o /tmp/mos18-mcc.so
	python3 tests/test_mcc.py /tmp/mos18-mcc.so

.PHONY: test-sdk sdk-demo
test: test-sdk
sdk-demo: | $(BUILD)
	python3 tools/sdk_build.py examples/sdk_demo.c -o $(BUILD)/sdk-demo.elf
test-sdk:
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -Dmain=mos_sdk_demo -Isdk/include -Isrc sdk/lib/libc.c src/memory.c examples/sdk_demo.c -o /tmp/mos19-sdk.so
	python3 tests/test_sdk.py /tmp/mos19-sdk.so
	python3 tools/sdk_build.py examples/sdk_demo.c -o /tmp/mos19-sdk-check.elf
	readelf -h /tmp/mos19-sdk-check.elf | grep AArch64

.PHONY: sdk-globals test-sdk2
test: test-sdk2
sdk-globals: | $(BUILD)
	python3 tools/sdk_build_v2.py examples/sdk_globals.c -o $(BUILD)/sdk-globals.elf
test-sdk2:
	python3 tools/sdk_build_v2.py examples/sdk_globals.c -o /tmp/mos191-globals.elf
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk2.c src/trusted_elf.c -o /tmp/mos191-loader-test
	/tmp/mos191-loader-test /tmp/mos191-globals.elf
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -Dmain=mos_sdk_globals -Isdk/include -Isrc sdk/lib/libc.c src/memory.c examples/sdk_globals.c -o /tmp/mos191-sdk.so
	python3 tests/test_sdk2_lib.py /tmp/mos191-sdk.so

.PHONY: sdk-files test-sdk-files
sdk-files: | $(BUILD)
	python3 tools/sdk_build_v2.py examples/sdk_files.c -o $(BUILD)/sdk-files.elf
test: test-sdk-files
test-sdk-files:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -Dmain=mos_sdk_files_demo -Isdk/include -Isrc -Itests/include sdk/lib/libc.c sdk/lib/stdio_files.c src/memory.c src/filesystem.c tests/test_sdk_files.c examples/sdk_files.c -o /tmp/mos192-sdk-files.so
	python3 tests/test_sdk_files.py /tmp/mos192-sdk-files.so
	python3 tools/sdk_build_v2.py examples/sdk_files.c -o /tmp/mos192-sdk-files.elf
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk_file_elf.c src/trusted_elf.c -o /tmp/mos192-loader-test
	/tmp/mos192-loader-test /tmp/mos192-sdk-files.elf
	readelf -l /tmp/mos192-sdk-files.elf

.PHONY: sdk-math test-sdk-math pico-fetch pico-build sdk-pico-math
test: test-sdk-math
sdk-math: | $(BUILD)
	python3 tools/sdk_build_v2.py --float examples/sdk_math.c -o $(BUILD)/sdk-math.elf
test-sdk-math:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -DMOS_SDK_FLOAT -Dmain=mos_sdk_math_demo -Isdk/include -Isrc -Itests/include sdk/lib/libc.c sdk/lib/math_boot.c sdk/lib/stdio_files.c src/memory.c src/filesystem.c tests/test_sdk_files.c tests/test_sdk_math_file.c examples/sdk_math.c -o /tmp/mos193-sdk-math.so
	python3 tests/test_sdk_math.py /tmp/mos193-sdk-math.so
	python3 tools/sdk_build_v2.py --float examples/sdk_math.c -o /tmp/mos193-sdk-math.elf
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk_file_elf.c src/trusted_elf.c -o /tmp/mos193-math-loader
	/tmp/mos193-math-loader /tmp/mos193-sdk-math.elf
pico-fetch:
	@mkdir -p third_party
	@test -d third_party/picolibc/.git || git clone --depth 1 --branch 1.8.10 https://github.com/picolibc/picolibc.git third_party/picolibc
	@test "$$(git -C third_party/picolibc describe --tags --exact-match)" = 1.8.10
pico-build:
	python3 tools/pico_math.py build
sdk-pico-math: | $(BUILD)
	python3 tools/pico_math.py demo

.PHONY: sdk-runtime test-sdk-runtime
sdk-runtime: | $(BUILD)
	python3 tools/sdk_build_v2.py --float examples/sdk_runtime.c -o $(BUILD)/sdk-runtime.elf
test: test-sdk-runtime
test-sdk-runtime:
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -DMOS_SDK_FLOAT -Dmain=mos_runtime_demo_main -Isdk/include -Isrc sdk/lib/libc.c sdk/lib/runtime.c sdk/lib/time.c src/memory.c tests/context_host.S tests/test_sdk_runtime.c examples/sdk_runtime.c -o /tmp/mos194-runtime.so
	@for arg in 0 1 2 3; do python3 tests/test_sdk_runtime.py /tmp/mos194-runtime.so $$arg || exit 1; done
	python3 tools/sdk_build_v2.py --float examples/sdk_runtime.c -o /tmp/mos194-runtime.elf
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk_file_elf.c src/trusted_elf.c -o /tmp/mos194-loader
	/tmp/mos194-loader /tmp/mos194-runtime.elf

.PHONY: mcc-template test-mcc-linked
mcc-template:
	python3 tools/mcc_template.py
test: test-mcc-linked
test-mcc-linked:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -shared -fPIC -Isrc src/mcc.c src/trusted_elf.c -o /tmp/mos195-mcc.so
	python3 tests/test_mcc_linked.py /tmp/mos195-mcc.so
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -Dmain=mos_linked_main -Isdk/include -Isrc sdk/lib/libc.c sdk/lib/runtime.c sdk/lib/time.c src/memory.c tests/context_host.S examples/mcc_linked_runtime.c tests/test_mcc_runtime.c -o /tmp/mos195-adapter.so
	python3 -c 'import ctypes as C; l=C.CDLL("/tmp/mos195-adapter.so"); l.linked_adapter_output.restype=C.c_char_p; assert l.linked_adapter_test()==0; assert l.linked_adapter_output()==b"42\nX"; print("PASS: actual linked runtime adapter and MicroLibC calls (host)")'

.PHONY: sdk-unicode test-sdk-unicode
test: test-sdk-unicode
sdk-unicode: | $(BUILD)
	python3 tools/sdk_build_v2.py --float examples/sdk_unicode.c -o $(BUILD)/sdk-unicode.elf
test-sdk-unicode:
	$(HOST_CC) -std=c17 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -DMOS_FENV_MODEL -Dmain=mos_runtime_demo_main -Isdk/include -Isrc sdk/lib/libc.c sdk/lib/runtime.c sdk/lib/wide.c sdk/lib/fenv.c sdk/lib/time.c src/memory.c tests/context_host.S tests/test_sdk_runtime.c tests/test_sdk_unicode.c examples/sdk_unicode.c -o /tmp/mos196-unicode.so
	python3 -c 'import ctypes as C; l=C.CDLL("/tmp/mos196-unicode.so"); l.runtime_output.restype=C.c_char_p; r=l.runtime_demo(0); assert r==0,(r,l.runtime_output()); r=l.unicode_edges(); assert r==0,r; print(l.runtime_output().decode()); print("PASS: all Unicode scalar round trips, invalid encodings, locale, wide strings, fenv register model")'
	python3 tools/sdk_build_v2.py --float examples/sdk_unicode.c -o /tmp/mos196-unicode.elf
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk_file_elf.c src/trusted_elf.c -o /tmp/mos196-loader
	/tmp/mos196-loader /tmp/mos196-unicode.elf

.PHONY: test-mcc-advanced
test: test-mcc-advanced
test-mcc-advanced:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -shared -fPIC -Isrc src/mcc.c src/trusted_elf.c -o /tmp/mos197-mcc.so
	python3 tests/test_mcc197.py /tmp/mos197-mcc.so

.PHONY: sdk-stdio sdk-math-extra test-sdk-stdio
sdk-stdio: | $(BUILD)
	python3 tools/sdk_build_v2.py examples/sdk_stdio.c -o $(BUILD)/sdk-stdio.elf
sdk-math-extra: | $(BUILD)
	python3 tools/sdk_build_v2.py --float examples/sdk_math_extra.c -o $(BUILD)/sdk-math-extra.elf
test: test-sdk-stdio
test-sdk-stdio:
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -DMOS_SDK_FLOAT -Dmain=mos_sdk_stdio_demo -Isdk/include -Isrc -Itests/include sdk/lib/libc.c sdk/lib/stdio_files.c sdk/lib/scan.c sdk/lib/math_boot.c sdk/lib/math_extra.c src/memory.c src/filesystem.c tests/test_sdk_files.c tests/test_sdk198.c examples/sdk_stdio.c -o /tmp/mos198-sdk.so
	python3 tests/test_sdk198.py /tmp/mos198-sdk.so
	python3 tools/sdk_build_v2.py examples/sdk_stdio.c -o /tmp/mos198-stdio.elf
	python3 tools/sdk_build_v2.py --float examples/sdk_math_extra.c -o /tmp/mos198-math.elf
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk_file_elf.c src/trusted_elf.c -o /tmp/mos198-loader
	/tmp/mos198-loader /tmp/mos198-stdio.elf
	/tmp/mos198-loader /tmp/mos198-math.elf

.PHONY: mld-template mld-demo test-mld
mld-template:
	python3 tools/mld_template.py
mld-demo: | $(BUILD)
	python3 tools/mld_object.py examples/mld_main.c -o $(BUILD)/mld-main.o
	python3 tools/mld_object.py examples/mld_math.c -o $(BUILD)/mld-math.o
test: test-mld
test-mld: mld-demo
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_mld.c src/mld.c src/trusted_elf.c -o /tmp/mos199-mld-test
	/tmp/mos199-mld-test $(BUILD)/mld-main.o $(BUILD)/mld-math.o $(BUILD)/mld-demo.elf
	python3 tests/test_mld_reference.py $(BUILD)/mld-main.o $(BUILD)/mld-math.o $(BUILD)/mld-demo.elf

.PHONY: sdk-stdin test-sdk-stdin
sdk-stdin: | $(BUILD)
	python3 tools/sdk_build_v2.py examples/sdk_stdin.c -o $(BUILD)/sdk-stdin.elf
test: test-sdk-stdin
test-sdk-stdin: sdk-stdin
	$(HOST_CC) -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin -fPIC -shared -Wl,-Bsymbolic -DMOS_SDK_HOST_TEST -Isdk/include -Isrc -Itests/include sdk/lib/libc.c sdk/lib/stdio_files.c sdk/lib/scan.c src/memory.c src/filesystem.c tests/test_sdk_files.c tests/test_sdk_stdin.c -o /tmp/mos1911-stdin.so
	python3 -c 'import ctypes as c; l=c.CDLL("/tmp/mos1911-stdin.so"); l.sdk_files_setup(); r=l.sdk_stdin_edges(); assert r==0,r; print("PASS: redirected stdin, scanf, EOF, pushback, fgets and 700-byte binary read through MicroFS")'
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -Werror -Isrc tests/test_sdk_file_elf.c src/trusted_elf.c -o /tmp/mos1911-loader
	/tmp/mos1911-loader $(BUILD)/sdk-stdin.elf

.PHONY: pico-probes
pico-probes: | $(BUILD)
	python3 tools/pico_math.py probes

# Manual verification only; intentionally no automated QEMU serial harness.
.PHONY: pico-smoke pico-core pico-all test-pico-restart
pico-smoke:
	python3 tools/pico_restart.py build smoke
pico-core:
	python3 tools/pico_restart.py build core
pico-all:
	python3 tools/pico_restart.py build all
test-pico-restart:
	python3 tests/test_pico_restart.py

# Separate upstream libc port; never required for normal guest boot.
.PHONY: pico-full-build pico-full-demo test-v20
pico-full-build:
	python3 tools/pico_sdk.py build
pico-full-demo:
	python3 tools/pico_sdk.py app examples/pico_full_demo.c -o build/pico-full-demo.elf
test-v20:
	python3 tests/test_v20.py

# Optional host window for the guest's native text UI (not a GPU driver).
.PHONY: run-ui
run-ui: all disk
	qemu-system-aarch64 -machine virt,virtualization=on \
		-global virtio-mmio.force-legacy=false -cpu cortex-a53 \
		-display gtk -serial vc:100Cx32C -monitor none \
		-device loader,file=$(BUILD)/loader.img,addr=0x70000000,cpu-num=0 \
		-drive if=none,file=$(DISK_IMAGE),format=raw,id=disk0,cache=writethrough \
		-device virtio-blk-device,drive=disk0 -m size=2G
