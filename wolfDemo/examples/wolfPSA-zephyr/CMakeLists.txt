# Copyright (C) 2026 wolfSSL Inc.
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.20.0)

# The wolfDemo board is not in Zephyr: its definition is in boards/
list(APPEND BOARD_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

# The PSA Crypto provider this build of the benchmark uses. The application
# is the same for all of them: only the Kconfig fragments differ.
#   mbedtls     Mbed TLS
#   wolfpsa     wolfPSA, wolfCrypt with its assembly
#   wolfpsa-hw  the same, and the AES and HASH hardware of the STM32
set(PROVIDER "wolfpsa" CACHE STRING
    "PSA Crypto provider: mbedtls, wolfpsa or wolfpsa-hw")
if(NOT PROVIDER MATCHES "^(mbedtls|wolfpsa|wolfpsa-hw)$")
  message(FATAL_ERROR
          "PROVIDER must be mbedtls, wolfpsa or wolfpsa-hw, not ${PROVIDER}")
endif()
string(REGEX REPLACE "-hw$" "" PROVIDER_LIB ${PROVIDER})
list(APPEND EXTRA_CONF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/${PROVIDER_LIB}.conf)
if(NOT PROVIDER STREQUAL PROVIDER_LIB)
  list(APPEND EXTRA_CONF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/${PROVIDER}.conf)
endif()

# The builds that take turns ("make"): MULTI is all of them in the order they
# run, this one among them. They share the 2 MB of flash equally, in whole
# 8 KB pages, see src/builds.c.
set(MULTI "" CACHE STRING "The builds that take turns, this one among them")
if(MULTI)
  set(NAME_mbedtls    "Mbed TLS")
  set(NAME_wolfpsa    "wolfPSA")
  set(NAME_wolfpsa-hw "wolfPSA HW")
  string(REGEX REPLACE "[ ,;]+" ";" MULTI_LIST "${MULTI}")
  list(LENGTH MULTI_LIST MULTI_COUNT)
  list(FIND MULTI_LIST ${PROVIDER} MULTI_PLACE)
  if(MULTI_PLACE LESS 0)
    message(FATAL_ERROR "${PROVIDER} is not one of MULTI: ${MULTI}")
  endif()
  set(MULTI_NAMES "")
  foreach(p ${MULTI_LIST})
    list(APPEND MULTI_NAMES "${NAME_${p}}")
  endforeach()
  list(JOIN MULTI_NAMES ", " MULTI_NAMES)
  math(EXPR MULTI_SIZE "0x200000 / ${MULTI_COUNT} / 0x2000 * 0x2000"
       OUTPUT_FORMAT HEXADECIMAL)
  math(EXPR MULTI_OFFSET "${MULTI_PLACE} * ${MULTI_SIZE}"
       OUTPUT_FORMAT HEXADECIMAL)
  set(CONFIG_BENCH_BUILDS ${MULTI_COUNT} CACHE STRING "" FORCE)
  set(CONFIG_BENCH_BUILD ${MULTI_PLACE} CACHE STRING "" FORCE)
  set(CONFIG_BENCH_BUILD_NAMES "\"${MULTI_NAMES}\"" CACHE STRING "" FORCE)
  set(CONFIG_BENCH_BUILD_SIZE ${MULTI_SIZE} CACHE STRING "" FORCE)
  set(CONFIG_FLASH_LOAD_SIZE ${MULTI_SIZE} CACHE STRING "" FORCE)
  set(CONFIG_FLASH_LOAD_OFFSET ${MULTI_OFFSET} CACHE STRING "" FORCE)
endif()

if(PROVIDER_LIB STREQUAL "wolfpsa")
  # The wolfCrypt configuration. wolfPSA reads it as well, to work out which
  # PSA algorithms there are, and needs its whole path for that.
  set(CONFIG_WOLFSSL_SETTINGS_FILE
      "\"${CMAKE_CURRENT_SOURCE_DIR}/src/user_settings.h\""
      CACHE STRING "wolfCrypt settings" FORCE)
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(wolfdemo_psa_bench)

target_sources(app PRIVATE
  src/main.c
  src/psa_bench.c
  src/leds.c
  src/provider_${PROVIDER_LIB}.c
)
target_sources_ifdef(CONFIG_BENCH_MULTI app PRIVATE src/builds.c)
target_sources_ifdef(CONFIG_BENCH_STM32_HW app PRIVATE src/stm32_hw.c)

if(PROVIDER_LIB STREQUAL "wolfpsa")
  # wolfCrypt's Thumb-2 assembly, which the wolfSSL module only builds for
  # its own configuration and not for a settings file. Each file is empty
  # unless src/user_settings.h turns its algorithm and WOLFSSL_ARMASM on.
  # With the STM32 hardware SHA-256 has no assembly, and the AES assembly is
  # there for its GHASH.
  set(WOLF_ARM ${ZEPHYR_WOLFSSL_MODULE_DIR}/wolfcrypt/src/port/arm)
  set(WOLF_ASM aes-asm_c sha512-asm_c sha3-asm_c chacha-asm_c poly1305-asm_c
               curve25519_c mlkem-asm_c)
  if(NOT CONFIG_BENCH_STM32_HW)
    list(APPEND WOLF_ASM sha256-asm_c)
  endif()
  foreach(f ${WOLF_ASM})
    target_sources(app PRIVATE ${WOLF_ARM}/thumb2-${f}.c)
  endforeach()
endif()
