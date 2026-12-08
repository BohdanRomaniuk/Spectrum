# Host-side checks for Spectrum-Modern. Run from this directory:
#
#   make            build and run the unit tests (strict warnings)
#   make sanitize   the same with AddressSanitizer and UBSan
#   make standards  compile every source as C++11, C++17 and C++23
#   make hal-check  syntax-check the ESP32 layer against the stub headers
#                   (legacy and standard I2S driver, ESP32 and ESP32-S3)
#   make preview    render PNG previews of every effect from synthetic music
#   make check      all of the above except the previews
#
# Only a C++ compiler and make are needed; nothing here runs on the ESP32.

CXX ?= g++
SRC_DIR := ../src
BUILD := build

WARNINGS := -Wall -Wextra -Wdouble-promotion -Wshadow -Wformat=2 -Werror
CXXFLAGS_BASE := -std=gnu++11 -O2 -g $(WARNINGS)

CORE_SOURCES := $(wildcard $(SRC_DIR)/core/*.cpp $(SRC_DIR)/audio/*.cpp $(SRC_DIR)/input/*.cpp \
                           $(SRC_DIR)/effects/*.cpp $(SRC_DIR)/engine/*.cpp $(SRC_DIR)/ui/*.cpp)
# Compiled on the host too: without ARDUINO_ARCH_ESP32 they must reduce to
# nothing (hal) or to empty entry points (App.cpp).
PLATFORM_SOURCES := $(wildcard $(SRC_DIR)/hal/*.cpp) $(SRC_DIR)/App.cpp
TEST_SOURCES := $(wildcard *.cpp)
HEADERS := $(wildcard $(SRC_DIR)/*.h $(SRC_DIR)/*/*.h *.h)

.PHONY: all test sanitize standards hal-check preview check clean

all: test

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/unit_tests: $(CORE_SOURCES) $(PLATFORM_SOURCES) $(TEST_SOURCES) $(HEADERS) | $(BUILD)
	$(CXX) $(CXXFLAGS_BASE) -o $@ $(CORE_SOURCES) $(PLATFORM_SOURCES) $(TEST_SOURCES) -lm

test: $(BUILD)/unit_tests
	./$(BUILD)/unit_tests

$(BUILD)/unit_tests_san: $(CORE_SOURCES) $(PLATFORM_SOURCES) $(TEST_SOURCES) $(HEADERS) | $(BUILD)
	$(CXX) -std=gnu++11 -O1 -g $(WARNINGS) -fsanitize=address,undefined -fno-omit-frame-pointer \
	    -fno-sanitize-recover=undefined -o $@ $(CORE_SOURCES) $(PLATFORM_SOURCES) $(TEST_SOURCES) -lm

sanitize: $(BUILD)/unit_tests_san
	./$(BUILD)/unit_tests_san

standards:
	@for std in gnu++11 gnu++17 gnu++2b; do \
	  echo "compiling with -std=$$std"; \
	  for f in $(CORE_SOURCES) $(PLATFORM_SOURCES); do \
	    $(CXX) -std=$$std $(WARNINGS) -Wdeprecated -fsyntax-only $$f || exit 1; \
	  done; \
	done

# The ESP32 layer is checked in four configurations: legacy I2S driver
# (Arduino-ESP32 2.0.x, IDF 4.4) and standard-mode driver (core 3.x, IDF 5),
# each for the first and the second I2S hardware generation.
HAL_FILES := $(wildcard $(SRC_DIR)/hal/*.cpp) $(SRC_DIR)/App.cpp
hal-check:
	@for idf in 4 5; do \
	  for target in "" "-DCONFIG_IDF_TARGET_ESP32S3=1"; do \
	    for std in gnu++11 gnu++17; do \
	      echo "IDF $$idf $${target:-(ESP32)} -std=$$std"; \
	      for f in $(HAL_FILES); do \
	        $(CXX) -std=$$std $(WARNINGS) -fsyntax-only -DARDUINO_ARCH_ESP32 -DSTUB_IDF_MAJOR=$$idf $$target \
	          -Istubs $$f || exit 1; \
	      done; \
	      $(CXX) -std=$$std $(WARNINGS) -fsyntax-only -DARDUINO_ARCH_ESP32 -DSTUB_IDF_MAJOR=$$idf $$target \
	        -Istubs -include Arduino.h -x c++ ../Spectrum-Modern.ino || exit 1; \
	    done; \
	  done; \
	done
	@echo "hal-check passed"

$(BUILD)/preview: tools/Preview.cpp tools/PngWriter.h $(CORE_SOURCES) $(HEADERS) | $(BUILD)
	$(CXX) $(CXXFLAGS_BASE) -o $@ tools/Preview.cpp $(CORE_SOURCES) -lm

preview: $(BUILD)/preview
	mkdir -p $(BUILD)/previews
	./$(BUILD)/preview $(BUILD)/previews

check: test sanitize standards hal-check

clean:
	rm -rf $(BUILD)
