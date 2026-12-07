# SPDX-License-Identifier: GPL-2.0-only
DEVKITPRO ?= /opt/devkitpro
LIBOUNCE := $(DEVKITPRO)/libounce
KAIHEN := ../kaihen
include $(LIBOUNCE)/switch2_cpu.mk
PREFIX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
OUT := build
ARCH := $(SWITCH2_CPU) -mtp=soft -fPIE
CXXFLAGS := $(ARCH) -std=gnu++20 -O2 -Wall -Wextra -Werror \
    -Wno-missing-field-initializers -fno-exceptions -fno-rtti \
    -ffunction-sections -fdata-sections -MMD -MP -D__SWITCH__ -D__SWITCH2__ \
    -I$(LIBOUNCE)/include -I$(KAIHEN)/libkaihen/include
LDFLAGS := $(ARCH) -specs=$(LIBOUNCE)/switch.specs -Wl,--gc-sections \
    -Wl,-Map,$(OUT)/sloperina-plugin.map
.DEFAULT_GOAL := all
.PHONY: all
all: $(OUT)/sloperina-loader.nso
$(OUT):
	mkdir -p $@
$(OUT)/main.o: source/main.cpp source/protocol.hpp source/stage.hpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@
$(OUT)/stage.o: source/stage.cpp source/stage.hpp source/profiles.hpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@
$(OUT)/plugin_runtime.o: $(KAIHEN)/libkaihen/source/plugin_runtime.cpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@
$(OUT)/plugin_server.o: $(KAIHEN)/libkaihen/source/plugin_server.cpp | $(OUT)
	$(PREFIX)g++ $(CXXFLAGS) -c $< -o $@
$(OUT)/libkaihen_plugin.a: $(OUT)/plugin_runtime.o $(OUT)/plugin_server.o
	$(PREFIX)ar rcs $@ $^
$(OUT)/sloperina-plugin.elf: $(OUT)/main.o $(OUT)/stage.o $(OUT)/libkaihen_plugin.a
	$(PREFIX)g++ $(LDFLAGS) $(OUT)/main.o $(OUT)/stage.o -L$(OUT) -lkaihen_plugin -L$(LIBOUNCE)/lib -lounce_core -o $@
$(OUT)/sloperina-loader.nso: $(OUT)/sloperina-plugin.elf
	$(DEVKITPRO)/tools/bin/elf2nso $< $@
-include $(OUT)/main.d $(OUT)/stage.d $(OUT)/plugin_runtime.d $(OUT)/plugin_server.d
