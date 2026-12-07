# SPDX-License-Identifier: GPL-2.0-only
DEVKITPRO ?= /opt/devkitpro
include $(DEVKITPRO)/libounce/switch2_rules

TARGET := sloperina-gz
OUT := build
OUTPUT := $(OUT)/$(TARGET)
APP_TITLE := Sloperina GZ
APP_AUTHOR := Local launcher
APP_VERSION := 0.5.2
APP_ICON := $(LIBNX)/default_icon.jpg
PREFIX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
ARCH := $(SWITCH2_CPU) -mtp=soft -fPIE
CPPFLAGS += -I$(LIBNX)/include -I../kaihen/libkaihen/include
CXXFLAGS := $(ARCH) -std=gnu++20 -O2 -Wall -Wextra -Werror \
    -Wno-missing-field-initializers -fno-exceptions -fno-rtti \
    -ffunction-sections -fdata-sections -MMD -MP
LDFLAGS := $(ARCH) -specs=$(LIBNX)/switch.specs -Wl,--gc-sections -Wl,-Map,$(OUTPUT).map
NROFLAGS := --icon=$(APP_ICON) --nacp=$(OUTPUT).nacp
OFILES := $(OUT)/main.o $(OUT)/stage.o $(OUT)/package.o $(OUT)/nso_transform.o $(OUT)/updater.o \
    $(OUT)/zstddeclib.o $(OUT)/zbic_ncount.o
LIBPATHS := -L$(LIBNX)/lib
LIBS := -lnx
LD := $(PREFIX)g++
NM := $(PREFIX)nm

.DEFAULT_GOAL := all
.PHONY: all
all: $(OUTPUT).nro

$(OUT):
	mkdir -p $@

$(OUT)/main.o: source/main.cpp source/package.hpp ../plugin/source/protocol.hpp ../plugin/source/profiles.hpp | $(OUT)
	$(PREFIX)g++ $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/stage.o: ../plugin/source/stage.cpp ../plugin/source/stage.hpp ../plugin/source/profiles.hpp | $(OUT)
	$(PREFIX)g++ $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/package.o: source/package.cpp source/package.hpp source/nso_transform.hpp ../plugin/source/profiles.hpp | $(OUT)
	$(PREFIX)g++ $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/nso_transform.o: source/nso_transform.cpp source/nso_transform.hpp | $(OUT)
	$(PREFIX)g++ $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/zstddeclib.o: vendor/zstddeclib.c | $(OUT)
	$(PREFIX)gcc $(ARCH) -std=gnu11 -O2 -ffunction-sections -fdata-sections -c $< -o $@

$(OUT)/zbic_ncount.o: vendor/zbic_ncount.c vendor/zstd_errors.h | $(OUT)
	$(PREFIX)gcc $(ARCH) -std=gnu11 -O2 -ffunction-sections -fdata-sections -c $< -o $@

$(OUT)/updater.o: source/updater.cpp source/updater.hpp | $(OUT)
	$(PREFIX)g++ $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUTPUT).elf: $(OFILES)
$(OUTPUT).nacp: | $(OUT)
$(OUTPUT).nro: $(OUTPUT).nacp

-include $(OFILES:.o=.d)
