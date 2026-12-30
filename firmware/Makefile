NPROC := $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
MAKEFLAGS += -j$(NPROC)

CXX      ?= c++
CXXFLAGS := -std=c++20 -O1 -g1 -Wall -Wextra -Wshadow -Werror \
            -fno-exceptions -fno-rtti -I. -Ivendor -MMD -MP \
            -DDOCTEST_CONFIG_NO_EXCEPTIONS_BUT_WITH_ALL_ASSERTS
FAST_LD  := $(shell command -v mold >/dev/null 2>&1 && echo -fuse-ld=mold || { command -v ld.lld >/dev/null 2>&1 && echo -fuse-ld=lld; })
LDFLAGS  := $(FAST_LD)

SANITIZE_FLAGS := -fsanitize=address,undefined,float-cast-overflow \
                  -fno-sanitize-recover=all -fno-omit-frame-pointer

BUILD := build

ifeq ($(ABI),ilp32)
ABI_SUFFIX := -ilp32
BUILD := build/ilp32
CXXFLAGS += -m32 -funsigned-char
endif

ifdef SANITIZE
BUILD := build/sanitize$(ABI_SUFFIX)
CXXFLAGS += $(SANITIZE_FLAGS)
endif

FUZZ_CXX ?= clang++
FUZZ_SECONDS_nmea ?= 30
FUZZ_SECONDS_air ?= 60
FUZZ_SECONDS_adsb ?= 30
FUZZ_SECONDS_adsb_assembly ?= 30
FUZZ_SECONDS_dfu ?= 30
FUZZ_SECONDS_wire_frame ?= 30
FUZZ_SECONDS_link ?= 90
FUZZ_SECONDS_peer_bravo ?= 60
FUZZ_SECONDS_peer_go ?= 60
FUZZ_BUILD := build/fuzz$(ABI_SUFFIX)
ifdef FUZZ
BUILD := $(FUZZ_BUILD)
CXX := $(FUZZ_CXX)
CXXFLAGS := $(patsubst -O1,-O2,$(CXXFLAGS)) $(SANITIZE_FLAGS) -fsanitize=fuzzer-no-link
endif

SRC := $(filter-out hardware/platform/zephyr/%,$(wildcard protocols/*/*.cpp core/*/*.cpp disciplines/*.cpp disciplines/*/*.cpp ui/*.cpp ui/*/*.cpp \
       hardware/parts/*/*.cpp runtime/*.cpp products/*/*.cpp products/*/pages/*.cpp products/*/services/*.cpp \
       simulator/world/*.cpp))
SRC := $(filter-out products/%/main.cpp %/test_%.cpp,$(SRC))

VENDOR_SRC := $(wildcard vendor/monocypher/*.c)
VENDOR_OBJ := $(patsubst %.c,$(BUILD)/%.o,$(VENDOR_SRC))

TEST_SRC := $(filter-out test/fuzz/% test/twister/% test/tla/% test/esbmc/% test/spock/%,$(wildcard test/*.cpp test/*/*.cpp test/*/*/*.cpp test/*/*/*/*.cpp)) \
            $(wildcard protocols/*/test/*.cpp protocols/*/test/*/*.cpp)

FUZZ_SRC := $(wildcard test/fuzz/fuzz_*.cpp)
FUZZ_NAMES := $(patsubst test/fuzz/fuzz_%.cpp,%,$(FUZZ_SRC))
FUZZ_OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(FUZZ_SRC))
FUZZERS := $(patsubst test/fuzz/%.cpp,$(BUILD)/%,$(FUZZ_SRC))

TEST_INSTANTIATION_SRC := test/support/host_instantiations.cpp test/support/host_rigs.cpp
FUZZ_SUPPORT_SRC := test/support/host_rigs.cpp
FUZZ_SUPPORT_OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(FUZZ_SUPPORT_SRC))
TEST_OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(filter-out $(TEST_INSTANTIATION_SRC),$(TEST_SRC)))
TEST_CXXFLAGS := $(patsubst -O1,-O0,$(CXXFLAGS)) -DSKYBLIP_HOST_TEST_EXTERN_TEMPLATES

OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(SRC) simulator/paired_simulator.cpp $(TEST_SRC)) $(VENDOR_OBJ)

$(TEST_OBJ): CXXFLAGS := $(TEST_CXXFLAGS)

BIN := $(BUILD)/skyblip_tests

EMCC ?= emcc
EMXX ?= em++
WEB_SRC := $(SRC) simulator/paired_simulator.cpp simulator/frontends/browser.cpp
WEB_DIST := $(BUILD)/browser
WEB_OUT := $(WEB_DIST)/skyblip-simulator.js
WEB_EMBED := $(WEB_DIST)/skyblip-simulator-embed.js
WEB_SCENARIOS := $(WEB_DIST)/skyblip-simulator-scenarios.json
WEB_BUILD := $(BUILD)/web
WEB_STAMP := $(BUILD)/web/emsdk-version
WEB_OBJ := $(patsubst %.cpp,$(WEB_BUILD)/%.o,$(WEB_SRC)) $(patsubst %.c,$(WEB_BUILD)/%.o,$(VENDOR_SRC))
WEB_CXXFLAGS := -std=c++20 -O2 -Wall -Wextra -Wshadow -Werror -I. -Ivendor -fno-exceptions -fno-rtti -MMD -MP

FUZZ_WIRE_NAMES := nmea adsb air adsb_assembly dfu wire_frame

.PHONY: test test-sanitize test-protocols fuzz fuzz-replay fuzz-quick fuzzers all clean browser watch tidy
all: test

test: $(BIN)
	ruby ../scripts/run_doctest.rb $(BIN) $(TEST_ARGS)

test-sanitize:
	@UBSAN_OPTIONS=print_stacktrace=1 $(MAKE) --no-print-directory test SANITIZE=1

PROTOCOLS_BUILD := $(BUILD)/protocols-alone
PROTOCOL_STACKS := $(filter-out common,$(patsubst protocols/%/,%,$(wildcard protocols/*/)))
PROTOCOLS_CXXFLAGS := $(filter-out -std=c++20 -I. -Ivendor -MMD -MP,$(CXXFLAGS)) -std=c++17
PROTOCOL_EXTENDS_adsl_edge := adsl

test-protocols: $(addprefix test-protocol-,$(PROTOCOL_STACKS))

test-protocol-%:
	@rm -rf $(PROTOCOLS_BUILD)/$*
	@mkdir -p $(PROTOCOLS_BUILD)/$*/tree/protocols $(PROTOCOLS_BUILD)/$*/tree/vendor
	cp -R protocols/common protocols/$* $(addprefix protocols/,$(PROTOCOL_EXTENDS_$*)) \
	  $(PROTOCOLS_BUILD)/$*/tree/protocols/
	$(foreach extended,$(PROTOCOL_EXTENDS_$*),rm -rf $(PROTOCOLS_BUILD)/$*/tree/protocols/$(extended)/test;)
	cp -R vendor/doctest $(PROTOCOLS_BUILD)/$*/tree/vendor/
	printf '#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN\n#include "doctest/doctest.h"\n' > $(PROTOCOLS_BUILD)/$*/main.cpp
	mkdir -p $(PROTOCOLS_BUILD)/$*/obj
	cd $(PROTOCOLS_BUILD)/$*/tree && \
	  { find protocols -name '*.cpp' | sort; printf '%s\n' ../main.cpp; } | \
	  xargs -P $(NPROC) -I{} sh -c 'f="$$1"; o="../obj/$$(printf "%s" "$$f" | tr "/." "__").o"; $(CXX) $(PROTOCOLS_CXXFLAGS) -I. -Ivendor -c "$$f" -o "$$o"' _ {}
	cd $(PROTOCOLS_BUILD)/$*/tree && $(CXX) $(PROTOCOLS_CXXFLAGS) ../obj/*.o -o ../$*_tests
	cd $(PROTOCOLS_BUILD)/$*/tree && $(CXX) $(PROTOCOLS_CXXFLAGS) -I. -fsyntax-only -x c++ protocols/$*/version.h
	$(PROTOCOLS_BUILD)/$*/$*_tests

fuzz:
	@$(MAKE) --no-print-directory fuzzers FUZZ=1
	@$(MAKE) --no-print-directory $(addprefix fuzz-run-,$(FUZZ_NAMES)) FUZZ=1

fuzz-replay:
	@$(MAKE) --no-print-directory fuzzers FUZZ=1
	@$(MAKE) --no-print-directory $(addprefix fuzz-replay-run-,$(FUZZ_NAMES)) FUZZ=1

fuzz-quick:
	@$(MAKE) --no-print-directory fuzzers FUZZ=1
	@$(MAKE) --no-print-directory $(addprefix fuzz-run-,$(FUZZ_WIRE_NAMES)) FUZZ=1 FUZZ_SECONDS=30

fuzzers: $(FUZZERS)

fuzz-replay-run-%:
	@test -d test/fuzz/corpus/$* && test -n "$$(find test/fuzz/corpus/$* -maxdepth 1 -type f | head -n 1)" \
	  || { echo "FAIL: missing checked-in seeds in test/fuzz/corpus/$*"; exit 1; }
	@mkdir -p $(FUZZ_BUILD)/corpus/$* $(FUZZ_BUILD)/crashes
	UBSAN_OPTIONS=print_stacktrace=1 $(FUZZ_BUILD)/fuzz_$* -runs=0 \
	  -artifact_prefix=$(FUZZ_BUILD)/crashes/$*- \
	  $(FUZZ_BUILD)/corpus/$* test/fuzz/corpus/$*

fuzz-run-%:
	@mkdir -p $(FUZZ_BUILD)/corpus/$* $(FUZZ_BUILD)/crashes
	UBSAN_OPTIONS=print_stacktrace=1 $(FUZZ_BUILD)/fuzz_$* -max_total_time=$(or $(FUZZ_SECONDS),$(FUZZ_SECONDS_$*)) \
	  -artifact_prefix=$(FUZZ_BUILD)/crashes/$*- \
	  $(addprefix -dict=,$(wildcard test/fuzz/$*.dict)) \
	  $(FUZZ_BUILD)/corpus/$* $(wildcard test/fuzz/corpus/$*)

fuzz-%:
	@$(MAKE) --no-print-directory $(FUZZ_BUILD)/fuzz_$* FUZZ=1
	@$(MAKE) --no-print-directory fuzz-run-$* FUZZ=1

$(BUILD)/fuzz_%: $(BUILD)/test/fuzz/fuzz_%.o $(patsubst %.cpp,$(BUILD)/%.o,$(SRC)) $(VENDOR_OBJ) $(FUZZ_SUPPORT_OBJ)
	$(CXX) $(CXXFLAGS) -fsanitize=fuzzer $^ -o $@ $(LDFLAGS)

TIDY      ?= clang-tidy
TIDY_SDK  := $(shell xcrun --show-sdk-path 2>/dev/null)
TIDY_ARGS := $(filter-out -MMD -MP -Werror,$(CXXFLAGS)) $(if $(TIDY_SDK),-isysroot $(TIDY_SDK))

tidy:
	@ruby ../scripts/run_tidy.rb "$(TIDY)" "$(TIDY_ARGS)" $(SRC)

$(BIN): $(OBJ)
	$(CXX) $(CXXFLAGS) $(OBJ) -o $@ $(LDFLAGS)

browser:
	@pinned=$$(ruby ../scripts/emsdk.rb "$(EMCC)") && set -- $$pinned && mkdir -p $(dir $(WEB_STAMP)) && \
	  { echo "$$1" | cmp -s - $(WEB_STAMP) || echo "$$1" > $(WEB_STAMP); } && \
	  $(MAKE) --no-print-directory $(WEB_OUT) $(WEB_EMBED) $(WEB_SCENARIOS) \
	    EMCC="$$2" EMXX="$${2%emcc}em++" WEB_BUILD="$(BUILD)/web/$$1"

$(WEB_BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(EMCC_WRAPPER) $(EMCC) $(WEB_CXXFLAGS) -c $< -o $@

$(WEB_BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(EMCC_WRAPPER) $(EMCC) $(WEB_CXXFLAGS) -x c++ -c $< -o $@

$(WEB_OUT): $(WEB_OBJ) $(WEB_STAMP)
	@mkdir -p $(WEB_DIST)
	$(EMXX) -O2 $(WEB_OBJ) \
	  -sEXPORTED_RUNTIME_METHODS=ccall,cwrap,HEAPU8 \
	  -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=0 \
	  -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web \
	  -o $(WEB_OUT)
	@echo "built $(WEB_DIST)/"

$(WEB_EMBED): simulator/web/embed.js
	@mkdir -p $(WEB_DIST)
	cp $< $@

$(WEB_SCENARIOS): $(wildcard scenarios/*.json) ../lib/simulator_scenarios.rb
	@mkdir -p $(WEB_DIST)
	ruby ../scripts/simulator_scenarios.rb scenarios > $@.tmp && mv $@.tmp $@

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -x c++ -c $< -o $@

WATCH ?= test
WATCH_SRC := protocols core disciplines ui ports hardware boards runtime products simulator scenarios test vendor

watch:
	watchexec $(addprefix -w ,$(WATCH_SRC)) -e cpp,h,c,js,json --debounce 400ms -- $(MAKE) --no-print-directory $(WATCH)

clean:
	rm -rf $(BUILD)

-include $(OBJ:.o=.d)
-include $(FUZZ_OBJ:.o=.d)
-include $(WEB_OBJ:.o=.d)
