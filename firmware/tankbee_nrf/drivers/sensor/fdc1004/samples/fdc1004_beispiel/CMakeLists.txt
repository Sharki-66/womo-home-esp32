# SPDX-FileCopyrightText: 2026 Hajo Harms
# SPDX-License-Identifier: MIT
#
# Minimalbeispiel für den FDC1004-Treiber auf dem XIAO nRF52840 (xiao_ble).
# Dient als Vorlage und als Build-Test für das Treibermodul.

cmake_minimum_required(VERSION 3.20.0)

# Treibermodul (zwei Ebenen höher) einbinden
list(APPEND EXTRA_ZEPHYR_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/../..)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(fdc1004_beispiel)

target_sources(app PRIVATE src/main.c)
