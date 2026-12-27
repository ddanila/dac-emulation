PC1715_OBJECTS = build/machines/robotron1715/pc1715.o
ROBOTRON_OBJECTS = build/machines/robotron1715m/disk.o build/machines/robotron1715m/robotron.o build/machines/robotron1715m/keyboard_board.o build/machines/robotron1715m/keyboard_cpu.o build/machines/robotron1715m/sio.o
CC ?= cc
AR ?= ar
NODE ?= node
CFLAGS ?= -O2 -g
CPPFLAGS += -Imachines/juku -Ithird_party/cpu/i8080 -Icommon/media -Icommon/trace
WARN = -std=c11 -Wall -Wextra -Werror
CORE = machines/juku/juku.c machines/juku/juk_disk.c machines/juku/juku_fdc.c \
       third_party/cpu/i8080/i8080.c common/media/media.c common/trace/trace.c
HOST = runners/native/juku_trace.c runners/native/juku_disk_file.c
OBJECTS = $(CORE:%.c=build/%.o)

.PHONY: all test clean
all: build/libdac-juku.a build/juku-trace

# Isolated experimental builds: never reuse normal objects with different flags.
build/juku-fdc-sync-test: tests/integration/juku_fdc_sync_test.c $(CORE) $(wildcard machines/juku/*.h machines/juku/*.inc third_party/cpu/i8080/*.h common/fdc/* common/media/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDAC_JUKU_EXPERIMENTAL_FDC_SYNC=1 tests/integration/juku_fdc_sync_test.c $(CORE) -o $@

build/i8080-io-wait-test: tests/integration/i8080_io_wait_test.c third_party/cpu/i8080/i8080.c third_party/cpu/i8080/i8080.h
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(filter %.c,$^) -o $@

.PHONY: test-juku-fdc-sync
test-juku-fdc-sync: build/juku-fdc-sync-test build/i8080-io-wait-test
	./build/i8080-io-wait-test
	./build/juku-fdc-sync-test
	./build/juku-fdc-snapshot-test


build/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -MMD -MP -c $< -o $@

build/libdac-juku.a: $(OBJECTS)
	$(AR) rcs $@ $^

build/juku-trace: $(HOST:%.c=build/%.o) build/libdac-juku.a
	$(CC) $(CFLAGS) $^ -o $@

build/support-test: tests/integration/support_test.c build/libdac-juku.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< build/libdac-juku.a -o $@

test: all build/support-test build/machines-test build/i8080-io-wait-test
	./build/support-test
	./build/machines-test
	./build/i8080-io-wait-test

clean:
	rm -rf build

-include $(OBJECTS:.o=.d) $(HOST:%.c=build/%.d)

Z80_OBJECTS = build/common/cpu/z80.o build/machines/vjuga/vjuga.o
all: build/vjuga-boot
build/vjuga-boot: build/runners/native/vjuga_boot.o $(Z80_OBJECTS)
	$(CC) $(CFLAGS) $^ -o $@
-include $(Z80_OBJECTS:.o=.d) build/runners/native/vjuga_boot.d

all: build/robotron-boot
build/robotron-monitor-capture: build/machines/robotron1715m/video_output.o build/runners/native/robotron_monitor_capture.o $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CFLAGS) $^ -o $@
-include build/runners/native/robotron_monitor_capture.d

# Local only: the monitor study has no CI job. One process per test file.
MONITOR_RUNTIME ?= $(CURDIR)/build/monitor/runtime-phase-a-gcc16-verified
MONITOR_TEST_JOBS ?= 6
.PHONY: test-monitor
test-monitor:
	cd verification/robotron-monitor/tests && ls test_*.py | MONITOR_RUNTIME=$(MONITOR_RUNTIME) xargs -P $(MONITOR_TEST_JOBS) -I{} python3 -m unittest discover -q -s . -t . -p {}

build/robotron-boot: build/runners/native/robotron_boot.o $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CFLAGS) $^ -o $@
-include build/runners/native/robotron_boot.d build/machines/robotron1715m/robotron.d

build/machines-test: tests/integration/machines_test.c $(ROBOTRON_OBJECTS) $(Z80_OBJECTS) build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

build/browser-reference: tests/integration/wasm_reference.c common/runtime/session.c build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

.PHONY: wasm test-wasm
wasm:
	bash runners/browser/build.sh
	python3 tools/build_demo.py

test-wasm: wasm
	"$(NODE)" tests/integration/browser_smoke.mjs

build/robotron-devices-test: tests/integration/robotron_devices_test.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

test: test-robotron-devices
.PHONY: test-robotron-devices
test-robotron-devices: build/robotron-devices-test
	./build/robotron-devices-test

-include $(ROBOTRON_OBJECTS:.o=.d)

build/robotron-keyboard-rom-test: tests/integration/robotron_keyboard_rom.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

build/dac-replay: runners/native/replay.c common/runtime/session.c build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

.PHONY: test-clock-wasm
test-clock-wasm:
	@mkdir -p build
	emcc -O2 -std=c11 $(CPPFLAGS) tests/integration/support_test.c $(CORE) -sENVIRONMENT=node -o build/support-test.cjs
	"$(NODE)" build/support-test.cjs

test: build/dac-replay
test-wasm: test-clock-wasm

RUNTIME_BUILD_ID := $(shell git describe --always --dirty --abbrev=40 --exclude='*' 2>/dev/null || echo unversioned)
RUNTIME_SOURCES = machines/robotron1715/pc1715.c common/runtime/session.c $(CORE) common/cpu/z80.c machines/vjuga/vjuga.c $(ROBOTRON_OBJECTS:build/%.o=%.c)
RUNTIME_HEADERS = machines/juku/profiles.inc machines/juku/keyboard.inc machines/robotron1715/video.inc $(wildcard machines/robotron1715m/generated/keyboard_cpu/*.h common/*/*.h machines/*/*.h third_party/cpu/i8080/*.h third_party/cpu/chips/*.h)

build/libdac-runtime.so: $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDAC_BUILD_ID='"$(RUNTIME_BUILD_ID)"' -fPIC -shared $(RUNTIME_SOURCES) -o $@

.PHONY: test-verification
test-verification: build/libdac-runtime.so build/runtime-test
	python3 -m unittest discover -s tests/verification -v
	./build/runtime-test

test: test-verification

build/runtime-test: tests/integration/runtime_test.c common/runtime/session.c common/runtime/observe.h common/runtime/session.h build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) tests/integration/runtime_test.c common/runtime/session.c build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS) -o $@


build/runtime-sanitize: tests/integration/runtime_test.c $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -std=c11 -O1 -g -fsanitize=address,undefined tests/integration/runtime_test.c $(RUNTIME_SOURCES) -o $@

.PHONY: test-runtime-sanitize
test-runtime-sanitize: build/runtime-sanitize build/pc1715-sanitize
	./build/runtime-sanitize
	./build/pc1715-sanitize

# Optional independent-reference check; MAME is never a normal CI dependency.
build/robotron-comparison: tests/integration/robotron_comparison.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

build/robotron-serial-comparison: tests/integration/robotron_serial_comparison.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

# Optional bounded historical keyboard qualification, never a dependency of test.
.PHONY: test-s600-workload
test-s600-workload: build/runtime-test build/robotron-keyboard-rom-test
	@test -n "$(S600_ROM)" || (echo 'Set S600_ROM to an external 2048-byte S600 image'; exit 2)
	./build/runtime-test --s600 "$(S600_ROM)"
	./build/robotron-keyboard-rom-test "$(S600_ROM)"

.PHONY: test-keyboard-controller audit-keyboard-controller qualify-keyboard-controller
test-keyboard-controller:
	python3 verification/robotron-keyboard/test_diagnostics.py
	python3 verification/robotron-keyboard/run.py

audit-keyboard-controller:
	python3 verification/robotron-keyboard/run.py --audit

qualify-keyboard-controller:
	@test -n "$(S600_ROM)" || (echo 'Set S600_ROM to an external 2 KB keyboard ROM'; exit 2)
	python3 verification/robotron-keyboard/run.py --audit --rom "$(S600_ROM)"

.PHONY: test-keyboard-coupled-boot
KEYBOARD_BOARD_ARGS ?=
test-keyboard-coupled-boot:
	@test -n "$(S600_ROM)" || (echo 'Set S600_ROM to the standard 2 KB S600 image'; exit 2)
	python3 verification/robotron-keyboard/analog/boot_cosim.py --rom "$(S600_ROM)" $(KEYBOARD_BOARD_ARGS)

.PHONY: test-keyboard-matrix-feedback
test-keyboard-matrix-feedback:
	python3 verification/robotron-keyboard/analog/matrix_cosim.py

.PHONY: test-keyboard-logic-feedback
test-keyboard-logic-feedback:
	python3 verification/robotron-keyboard/analog/logic_cosim.py $(KEYBOARD_LOGIC_ARGS)

.PHONY: test-keyboard-serial-feedback
test-keyboard-serial-feedback:
	python3 verification/robotron-keyboard/analog/serial_cosim.py

.PHONY: test-keyboard-data-drive qualify-keyboard-data-drive
test-keyboard-data-drive:
	python3 verification/robotron-keyboard/analog/bus_timing_probe.py

qualify-keyboard-data-drive: test-keyboard-data-drive
	@test -n "$(S600_ROM)" || (echo 'Set S600_ROM to the standard S600 image'; exit 2)
	python3 verification/robotron-keyboard/analog/firmware_drive_compare.py --rom "$(S600_ROM)"

.PHONY: test-keyboard-resolved-bus qualify-keyboard-resolved-bus
test-keyboard-resolved-bus:
	python3 verification/robotron-keyboard/analog/resolved_bus_probe.py

qualify-keyboard-resolved-bus: test-keyboard-resolved-bus
	@test -n "$(S600_ROM)" || (echo 'Set S600_ROM to the standard S600 image'; exit 2)
	python3 verification/robotron-keyboard/analog/firmware_drive_compare.py --rom "$(S600_ROM)" --resolved-bus --out build/keyboard-controller-analog/firmware-resolved-bus

.PHONY: characterize-keyboard-devices
characterize-keyboard-devices:
	python3 verification/robotron-keyboard/analog/device_probe.py

.PHONY: qualify-keyboard-firmware-io
KEYBOARD_IO_SCENARIO ?= verification/robotron-keyboard/analog/scenarios/single-press.json
KEYBOARD_IO_OUT ?= build/keyboard-controller-analog/firmware-io
KEYBOARD_IO_TIMEOUT_SECONDS ?= 1800
KEYBOARD_IO_QUALIFY_TIMEOUT_SECONDS ?= 1800
KEYBOARD_IO_COARSE_STEP_NS ?= 50
KEYBOARD_IO_FINE_STEP_NS ?= 25
KEYBOARD_IO_ARGS ?=
KEYBOARD_IO_LEDS ?= 0
KEYBOARD_IO_LED_ARGS = $(if $(filter 1,$(KEYBOARD_IO_LEDS)),--require-led-activity,)
qualify-keyboard-firmware-io:
	@test -n "$(S600_ROM)" || (echo 'Set S600_ROM to the standard S600 image'; exit 2)
	python3 verification/robotron-keyboard/analog/firmware_io_cosim.py --rom "$(S600_ROM)" --scenario "$(KEYBOARD_IO_SCENARIO)" $(KEYBOARD_IO_LED_ARGS) $(KEYBOARD_IO_ARGS) --timeout-seconds "$(KEYBOARD_IO_TIMEOUT_SECONDS)" --step-ns "$(KEYBOARD_IO_COARSE_STEP_NS)" --out "$(KEYBOARD_IO_OUT)/coarse"
	python3 verification/robotron-keyboard/analog/firmware_io_cosim.py --rom "$(S600_ROM)" --scenario "$(KEYBOARD_IO_SCENARIO)" $(KEYBOARD_IO_LED_ARGS) $(KEYBOARD_IO_ARGS) --timeout-seconds "$(KEYBOARD_IO_TIMEOUT_SECONDS)" --step-ns "$(KEYBOARD_IO_FINE_STEP_NS)" --out "$(KEYBOARD_IO_OUT)/fine"
	python3 verification/robotron-keyboard/analog/qualify_io_pair.py "$(KEYBOARD_IO_OUT)/coarse" "$(KEYBOARD_IO_OUT)/fine" --scenario "$(KEYBOARD_IO_SCENARIO)" --timeout-seconds "$(KEYBOARD_IO_QUALIFY_TIMEOUT_SECONDS)" --out "$(KEYBOARD_IO_OUT)/qualification"

.PHONY: qualify-keyboard-board-scenario
KEYBOARD_BOARD_SCENARIO ?= verification/robotron-keyboard/analog/scenarios/single-press.json
KEYBOARD_BOARD_OUT ?= build/keyboard-controller-analog/board-scenario
KEYBOARD_BOARD_TIMEOUT_SECONDS ?= 14400
KEYBOARD_BOARD_GATE_PROFILE ?= nominal
KEYBOARD_BOARD_COARSE_STEP_NS ?= 10
KEYBOARD_BOARD_FINE_STEP_NS ?= 5
qualify-keyboard-board-scenario:
	@test -n "$(S600_ROM)" || (echo "Set S600_ROM to the standard S600 image"; exit 1)
	python3 verification/robotron-keyboard/analog/boot_cosim.py --rom "$(S600_ROM)" --electrical-matrix --electrical-outputs --scenario "$(KEYBOARD_BOARD_SCENARIO)" $(KEYBOARD_BOARD_ARGS) --gate-profile "$(KEYBOARD_BOARD_GATE_PROFILE)" --timeout-seconds "$(KEYBOARD_BOARD_TIMEOUT_SECONDS)" --step-ns "$(KEYBOARD_BOARD_COARSE_STEP_NS)" --bridge-delay-ns 10 --out "$(KEYBOARD_BOARD_OUT)/coarse"
	python3 verification/robotron-keyboard/analog/boot_cosim.py --rom "$(S600_ROM)" --electrical-matrix --electrical-outputs --scenario "$(KEYBOARD_BOARD_SCENARIO)" $(KEYBOARD_BOARD_ARGS) --gate-profile "$(KEYBOARD_BOARD_GATE_PROFILE)" --timeout-seconds "$(KEYBOARD_BOARD_TIMEOUT_SECONDS)" --step-ns "$(KEYBOARD_BOARD_FINE_STEP_NS)" --bridge-delay-ns 10 --out "$(KEYBOARD_BOARD_OUT)/fine"
	python3 verification/robotron-keyboard/analog/qualify_board_pair.py "$(KEYBOARD_BOARD_OUT)/coarse" "$(KEYBOARD_BOARD_OUT)/fine" --out "$(KEYBOARD_BOARD_OUT)/qualification.json"

# Production keyboard backend; the legacy fixture is not linked into machines.
build/keyboard-backend-test: tests/integration/keyboard_backend_test.c build/machines/robotron1715m/keyboard_board.o build/machines/robotron1715m/keyboard_cpu.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

test: test-keyboard-backend
.PHONY: test-keyboard-backend
test-keyboard-backend: build/keyboard-backend-test
	python3 tools/generate_keyboard_cpu.py --check
	./build/keyboard-backend-test

-include $(PC1715_OBJECTS:.o=.d)

all: build/pc1715-probe
build/pc1715-probe: runners/native/pc1715_probe.c $(PC1715_OBJECTS) build/common/cpu/z80.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

build/pc1715-test: tests/integration/pc1715_test.c common/runtime/session.c build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

.PHONY: test-pc1715
test-pc1715: build/pc1715-test
	./build/pc1715-test

test: test-pc1715

build/pc1715-fault-probe: verification/pc1715-faults/probe.c $(PC1715_OBJECTS) build/common/cpu/z80.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

.PHONY: test-pc1715-faults
test-pc1715-faults: build/pc1715-fault-probe
	python3 -m unittest discover -s verification/pc1715-faults -p 'test_*.py'

test: test-pc1715-faults

build/pc1715-sanitize: tests/integration/pc1715_test.c $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -std=c11 -O1 -g -fsanitize=address,undefined tests/integration/pc1715_test.c $(RUNTIME_SOURCES) -o $@

# Caller-supplied custom ROM/CAS; clocked serial peer and fault injection.
build/robotron-rom-monitor: tests/integration/robotron_rom_monitor.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@
build/keyboard-dive-test: tests/integration/keyboard_dive_test.c common/runtime/session.c common/runtime/keyboard_dive.inc build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(filter-out %.inc,$^) -o $@
.PHONY: test-keyboard-dive
test-keyboard-dive: build/keyboard-dive-test
	./build/keyboard-dive-test
test: test-keyboard-dive
.PHONY: test-keyboard-dive-wasm
test-keyboard-dive-wasm: wasm build/keyboard-dive-test
	"$(NODE)" tests/integration/keyboard_dive_wasm.mjs
# Direct session.c links do not emit compiler dependency files for its include.
build/browser-reference build/dac-replay build/runtime-test build/pc1715-test build/libdac-runtime.so: .EXTRA_PREREQS = common/runtime/keyboard_dive.inc

build/browser-reference build/dac-replay build/runtime-test build/pc1715-test build/libdac-runtime.so build/keyboard-dive-test: .EXTRA_PREREQS += common/runtime/journey.inc

build/journey-test: tests/integration/journey_test.c common/runtime/session.c common/runtime/journey.inc common/runtime/keyboard_dive.inc build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(filter-out %.inc,$^) -o $@
.PHONY: test-journey test-journey-wasm
test-journey: build/journey-test
	./build/journey-test
test: test-journey
test-journey-wasm: wasm build/journey-test
	"$(NODE)" tests/integration/journey_wasm.mjs

# Headless 81-240A bring-up, independent of stock firmware/media.
.PHONY: test-kaypro2
test-kaypro2: build/test-kaypro2
	./build/test-kaypro2
build/test-kaypro2: tests/kaypro2_test.c machines/kaypro2/kaypro2.c machines/kaypro2/kaypro2.h $(wildcard common/fdc/*) common/cpu/z80.c common/trace/trace.c
	mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -I. tests/kaypro2_test.c machines/kaypro2/kaypro2.c machines/juku/juku_fdc.c machines/juku/juk_disk.c common/media/media.c common/cpu/z80.c common/trace/trace.c -o $@

test: test-kaypro2

build/robotron-receive-phase: tests/integration/robotron_receive_phase.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

build/robotron-bank-bus: tests/integration/robotron_bank_bus.c $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CFLAGS) $(WARN) $^ -o $@
.PHONY: test-robotron-bank-bus
test-robotron-bank-bus: build/robotron-bank-bus
	./build/robotron-bank-bus
test: test-robotron-bank-bus

build/test-kaypro2-fdc: tests/kaypro2_fdc_test.c machines/kaypro2/kaypro2.c machines/kaypro2/kaypro2.h $(wildcard common/fdc/*)
	mkdir -p build
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -I. tests/kaypro2_fdc_test.c machines/kaypro2/kaypro2.c machines/juku/juku_fdc.c machines/juku/juk_disk.c common/media/media.c common/cpu/z80.c common/trace/trace.c -o $@
test-kaypro2-fdc: build/test-kaypro2-fdc
	./build/test-kaypro2-fdc
test: test-kaypro2-fdc

# Optional video observer; does not alter the machine snapshot ABI.
build/robotron-video-output-test: tests/integration/robotron_video_output_test.c build/machines/robotron1715m/video_output.o $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@
.PHONY: test-robotron-video-output
test: test-robotron-video-output
test-robotron-video-output: build/robotron-video-output-test
	./build/robotron-video-output-test
-include build/machines/robotron1715m/video_output.d

build/robotron-signal-pattern: runners/native/robotron_signal_pattern.c build/machines/robotron1715m/video_output.o $(ROBOTRON_OBJECTS) build/common/cpu/z80.o build/common/media/media.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@

build/pc1715-crt-capture: runners/native/pc1715_crt_capture.c $(PC1715_OBJECTS) build/common/cpu/z80.o build/common/trace/trace.o
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@
build/pc1715-video-test: tests/integration/pc1715_video_test.c common/runtime/session.c build/libdac-juku.a $(Z80_OBJECTS) $(ROBOTRON_OBJECTS) $(PC1715_OBJECTS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@
.PHONY: test-pc1715-video
test: test-pc1715-video
test-pc1715-video: build/pc1715-video-test
	./build/pc1715-video-test

build/pc1715-video-sanitize: tests/integration/pc1715_video_test.c $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -std=c11 -O1 -g -fsanitize=address,undefined tests/integration/pc1715_video_test.c $(RUNTIME_SOURCES) -o $@

build/juku-video-test: tests/integration/juku_video_test.c build/libdac-juku.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< build/libdac-juku.a -o $@
.PHONY: test-juku-video
test-juku-video: build/juku-video-test
	./build/juku-video-test
test: test-juku-video
build/libdac-runtime.so build/runtime-test build/browser-reference: .EXTRA_PREREQS += machines/juku/video.inc

build/juku-video-capture: verification/juku-video/capture.c build/libdac-juku.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< build/libdac-juku.a -o $@

build/juku-scroll-capture: verification/juku-scroll/capture.c build/libdac-juku.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< build/libdac-juku.a -o $@

build/libdac-fdc-experimental.so: $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDAC_JUKU_EXPERIMENTAL_FDC_SYNC=1 -fPIC -shared $(RUNTIME_SOURCES) -o $@

build/juku-fdc-snapshot-test: tests/integration/juku_fdc_snapshot_test.c build/libdac-fdc-experimental.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDAC_JUKU_EXPERIMENTAL_FDC_SYNC=1 $^ -o $@

test-juku-fdc-sync: build/juku-fdc-snapshot-test

EMCC ?= emcc
build/fdc-experimental.mjs: $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	@mkdir -p build
	$(EMCC) $(CPPFLAGS) -O2 -std=c11 -DDAC_JUKU_EXPERIMENTAL_FDC_SYNC=1 $(RUNTIME_SOURCES) -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sFILESYSTEM=0 -sEXPORTED_RUNTIME_METHODS=HEAPU8 -sEXPORTED_FUNCTIONS='["_malloc","_free","_dac_create","_dac_load","_dac_mount","_dac_power","_dac_reset","_dac_run","_dac_key","_dac_video","_dac_width","_dac_height","_dac_disk_data","_dac_disk_size","_dac_state_size","_dac_state_save","_dac_state_load","_dac_destroy"]' -o $@

build/juku-fdc-snapshot-test.cjs: tests/integration/juku_fdc_snapshot_test.c $(RUNTIME_SOURCES) $(RUNTIME_HEADERS)
	$(EMCC) $(CPPFLAGS) -O2 -std=c11 -DDAC_JUKU_EXPERIMENTAL_FDC_SYNC=1 tests/integration/juku_fdc_snapshot_test.c $(RUNTIME_SOURCES) -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=4194304 -o $@

.PHONY: test-juku-fdc-sync-wasm
test-juku-fdc-sync-wasm: build/juku-fdc-snapshot-test.cjs
	$(NODE) $<

# Opt-in historical controller-interface checks; no additional CI job.
build/juku-fdc-variants-test: tests/integration/juku_fdc_variants_test.c $(CORE) $(wildcard machines/juku/*.h machines/juku/*.inc third_party/cpu/i8080/*.h common/fdc/* common/media/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< $(CORE) -o $@

build/juku-fdc-variants-paced-test: tests/integration/juku_fdc_variants_test.c $(CORE) $(wildcard machines/juku/*.h machines/juku/*.inc third_party/cpu/i8080/*.h common/fdc/* common/media/*.h)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -DDAC_JUKU_EXPERIMENTAL_FDC_SYNC=1 $< $(CORE) -o $@

.PHONY: test-juku-fdc-variants
test-juku-fdc-variants: build/juku-fdc-variants-test build/juku-fdc-variants-paced-test
	./build/juku-fdc-variants-test
	./build/juku-fdc-variants-paced-test

build/juku-profiles-test: tests/integration/juku_profiles_test.c tests/integration/juku_keyboard_test.inc $(RUNTIME_SOURCES) $(RUNTIME_HEADERS) machines/juku/profiles.inc machines/juku/keyboard.inc
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $< $(RUNTIME_SOURCES) -o $@
.PHONY: test-juku-profiles
test: test-juku-profiles
test-juku-profiles: build/juku-profiles-test
	./build/juku-profiles-test

build/juku-profiles-test.cjs: tests/integration/juku_profiles_test.c tests/integration/juku_keyboard_test.inc $(RUNTIME_SOURCES) $(RUNTIME_HEADERS) machines/juku/profiles.inc machines/juku/keyboard.inc
	@mkdir -p build
	$(EMCC) $(CPPFLAGS) -O2 -std=c11 $< $(RUNTIME_SOURCES) -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=4194304 -o $@
.PHONY: test-juku-profiles-wasm
test-juku-profiles-wasm: build/juku-profiles-test.cjs
	$(NODE) $<

build/juku-profiles-sanitize: tests/integration/juku_profiles_test.c tests/integration/juku_keyboard_test.inc $(RUNTIME_SOURCES) $(RUNTIME_HEADERS) machines/juku/profiles.inc machines/juku/keyboard.inc
	@mkdir -p build
	$(CC) $(CPPFLAGS) -O1 -g $(WARN) -fsanitize=address,undefined -fno-omit-frame-pointer $< $(RUNTIME_SOURCES) -o $@
.PHONY: test-juku-profiles-sanitize
test-juku-profiles-sanitize: build/juku-profiles-sanitize
	./build/juku-profiles-sanitize

.PHONY: test-iskra-p6
test: test-iskra-p6
test-iskra-p6: build/iskra-p6-test
	./build/iskra-p6-test

build/iskra-p6-test: tests/integration/iskra_p6.c machines/iskra1256/p6.c machines/iskra1256/p6.h machines/iskra1256/decode.c machines/iskra1256/decode.h
	mkdir -p build
	$(CC) $(CFLAGS) -I. $(filter %.c,$^) -o $@

.PHONY: test-iskra-keyboard
test: test-iskra-keyboard
test-iskra-keyboard: build/iskra-keyboard-test
	./build/iskra-keyboard-test

build/iskra-keyboard-test: tests/integration/iskra_keyboard.c machines/iskra1256/keyboard.c machines/iskra1256/keyboard.h
	mkdir -p build
	$(CC) $(CFLAGS) -I. $(filter %.c,$^) -o $@

.PHONY: test-iskra-sequencer
test: test-iskra-sequencer
test-iskra-sequencer: build/iskra-sequencer-test
	./build/iskra-sequencer-test

build/iskra-sequencer-test: tests/integration/iskra_sequencer.c $(foreach part,fetch timing sequencer p6 decode,machines/iskra1256/$(part).c machines/iskra1256/$(part).h)
	mkdir -p build
	$(CC) $(CFLAGS) -I. $(filter %.c,$^) -o $@

.PHONY: test-iskra-machine
test: test-iskra-machine
test-iskra-machine: build/iskra-machine-test
	./build/iskra-machine-test

build/iskra-machine-test: tests/integration/iskra_machine.c $(foreach part,memory datapath ram alu machine keyboard timing sequencer p6 decode,machines/iskra1256/$(part).c machines/iskra1256/$(part).h)
	mkdir -p build
	$(CC) $(CFLAGS) -I. $(filter %.c,$^) -o $@

.PHONY: test-iskra-functional
test: test-iskra-functional
test-iskra-functional: build/iskra-functional-test
	./build/iskra-functional-test

build/iskra-functional-test: tests/integration/iskra_functional.c machines/iskra1256/bosgi.h $(foreach part,functional keyboard screen,machines/iskra1256/$(part).c machines/iskra1256/$(part).h) machines/iskra1256/isa.h machines/iskra1256/cassette.h machines/iskra1256/crb.h machines/iskra1256/unharvard.h
	mkdir -p build
	$(CC) $(CFLAGS) -I. $(filter %.c,$^) -o $@

.PHONY: test-iskra-assembly
test: test-iskra-assembly
test-iskra-assembly: build/iskra-assembly-test
	./$<

build/iskra-assembly-test: tests/integration/iskra_assembly.c machines/iskra1256/assembly.c machines/iskra1256/assembly.h machines/iskra1256/isa.h
	mkdir -p build
	$(CC) -std=c11 -Wall -Wextra -Werror -Imachines/iskra1256 $(filter %.c,$^) -o $@

URAL1 = machines/ural1/ural1.c machines/ural1/ural1.h
build/ural1-run: runners/native/ural1_run.c $(URAL1)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -Imachines/ural1 $(CFLAGS) $(WARN) $(filter %.c,$^) -o $@

build/ural1-exact: runners/native/ural1_run.c $(URAL1)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -Imachines/ural1 $(CFLAGS) $(WARN) -DDAC_URAL1_EXACT_PRODUCT $(filter %.c,$^) -o $@

build/ural1-test: tests/integration/ural1_test.c $(URAL1)
	@mkdir -p build
	$(CC) $(CPPFLAGS) -Imachines/ural1 $(CFLAGS) $(WARN) $(filter %.c,$^) -o $@

.PHONY: test-ural1
test-ural1: build/ural1-run build/ural1-test
	./build/ural1-test
	python3 tests/integration/ural1_run.py
	python3 tests/integration/ural1_time.py

.PHONY: wasm-ural1
wasm-ural1: build/ural1.wasm
build/ural1.wasm: runners/browser/ural.c machines/ural1/ural1.c machines/ural1/ural1.h
	mkdir -p build
	$(EMCC) -std=c11 -Oz -Wall -Wextra -Werror -Imachines/ural1 $(filter %.c,$^) --no-entry -sINITIAL_MEMORY=33554432 -o $@
build/libdac-runtime.so build/runtime-test build/browser-reference build/dac-replay: .EXTRA_PREREQS += common/runtime/juku_host.inc
