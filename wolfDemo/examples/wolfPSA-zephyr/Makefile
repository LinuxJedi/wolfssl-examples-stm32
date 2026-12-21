# Makefile
#
# Copyright (C) 2026 wolfSSL Inc.
# SPDX-License-Identifier: GPL-3.0-or-later
#
# wolfDemo PSA Crypto benchmark on Zephyr: the same application with PSA
# Crypto from Mbed TLS and from wolfPSA. This wraps west, see README.md.
#
#   make setup            # once: the Zephyr workspace, into ZEPHYR_WS
#   make                  # the builds in one image, build/psa-bench.hex
#   make flash            # ... and flash it with OpenOCD
#   make mbedtls          # Mbed TLS alone, build/mbedtls/zephyr/zephyr.hex
#   make wolfpsa          # wolfPSA alone
#   make wolfpsa-hw       # wolfPSA with the STM32 AES and HASH alone
#   make flash-mbedtls    # build and flash one of those
#   make flash-wolfpsa
#   make flash-wolfpsa-hw
#   make clean
#
# Optional variables:
#   ZEPHYR_WS         = ~/zephyr-wolfdemo  (the Zephyr workspace)
#   MULTI             = "mbedtls wolfpsa wolfpsa-hw"  (the builds of "make",
#                                           in the order they run)
#   OPENOCD_INTERFACE = stlink             (or jlink)
#   WEST_ARGS         =                    (more for west build, "-p" to
#                                           build from nothing)

ZEPHYR_WS ?= $(HOME)/zephyr-wolfdemo
BOARD     := wolfdemo
BUILD     := $(CURDIR)/build

# west and the Python that Zephyr's scripts need are in the workspace
VENV := $(ZEPHYR_WS)/.venv/bin
WEST := $(VENV)/west
export PATH := $(VENV):$(PATH)

# The toolchain. With nothing chosen it is the arm-none-eabi-gcc on the PATH,
# the one the other wolfDemo examples are built with. Set
# ZEPHYR_TOOLCHAIN_VARIANT=zephyr to use the Zephyr SDK instead.
ifeq ($(origin ZEPHYR_TOOLCHAIN_VARIANT),undefined)
  ARM_GCC := $(shell command -v arm-none-eabi-gcc 2>/dev/null)
  ifneq ($(ARM_GCC),)
    export ZEPHYR_TOOLCHAIN_VARIANT := gnuarmemb
    export GNUARMEMB_TOOLCHAIN_PATH ?= $(patsubst %/bin/,%,$(dir $(ARM_GCC)))
  endif
endif

# Every build there is, and the builds of "make" in the order they run. They
# share the flash equally: CMakeLists.txt works out the place of each.
BUILDS    := mbedtls wolfpsa wolfpsa-hw
MULTI     ?= mbedtls wolfpsa wolfpsa-hw
MULTI_HEX := $(BUILD)/psa-bench.hex
ifneq ($(filter-out $(BUILDS),$(MULTI)),)
  $(error MULTI is some of: $(BUILDS))
endif

# $(call west-build,<provider>,<build directory>,<more for CMake>)
west-build = cd $(ZEPHYR_WS) && $(WEST) build -b $(BOARD) -d $(2) \
             $(WEST_ARGS) $(CURDIR) -- -DPROVIDER=$(1) $(3)

.PHONY: all multi setup flash clean check-ws $(BUILDS) $(BUILDS:%=flash-%) \
        $(MULTI:%=multi-%)

all: multi

check-ws:
	@test -x $(WEST) || { \
	  echo "No Zephyr workspace in $(ZEPHYR_WS): run \"make setup\","; \
	  echo "or set ZEPHYR_WS to the one that \"make setup\" made."; \
	  exit 1; }

# The workspace: a Python environment with west, then what west.yml lists,
# without the history. It can be run again after west.yml changes.
setup:
	mkdir -p $(ZEPHYR_WS)/manifest
	test -x $(WEST) || { python3 -m venv $(ZEPHYR_WS)/.venv && \
	    $(VENV)/pip install west; }
	cp west.yml $(ZEPHYR_WS)/manifest/west.yml
	test -d $(ZEPHYR_WS)/.west || \
	    { cd $(ZEPHYR_WS) && $(WEST) init -l manifest; }
	cd $(ZEPHYR_WS) && $(WEST) update --narrow -o=--depth=1
	$(VENV)/pip install -r $(ZEPHYR_WS)/zephyr/scripts/requirements-base.txt

# One provider on its own: it runs the benchmark again and again
$(BUILDS): check-ws
	$(call west-build,$@,$(BUILD)/$@,)

# All of them: a build of each for its own part of the flash ...
$(MULTI:%=multi-%): multi-%: check-ws
	$(call west-build,$*,$(BUILD)/multi/$*,-DMULTI="$(MULTI)")

# ... and those as one file
multi: $(MULTI:%=multi-%)
	$(VENV)/python3 $(ZEPHYR_WS)/zephyr/scripts/build/mergehex.py \
	    -o $(MULTI_HEX) \
	    $(foreach p,$(MULTI),$(BUILD)/multi/$(p)/zephyr/zephyr.hex)
	@echo
	@echo "Built $(MULTI_HEX): $(MULTI)"

OPENOCD_INTERFACE ?= stlink

# $(call openocd-flash,<hex file>)
openocd-flash = openocd -f interface/$(OPENOCD_INTERFACE).cfg \
    $(if $(filter jlink,$(OPENOCD_INTERFACE)),-c "transport select swd") \
    -f target/stm32u5x.cfg -c "program $(1) verify reset exit"

flash: multi
	$(call openocd-flash,$(MULTI_HEX))

$(BUILDS:%=flash-%): flash-%: %
	$(call openocd-flash,$(BUILD)/$*/zephyr/zephyr.hex)

clean:
	rm -rf $(BUILD)
