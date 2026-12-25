# SPDX-FileCopyrightText: 2026 Hajo Harms
# SPDX-License-Identifier: MIT
#
# TankBee auf Seeed XIAO nRF52840 (nRF Connect SDK v3.4.1, Board xiao_ble)

cmake_minimum_required(VERSION 3.20.0)

# FDC1004-Treiber (Out-of-tree-Modul), muss vor find_package(Zephyr) stehen
list(APPEND EXTRA_ZEPHYR_MODULES ${CMAKE_CURRENT_SOURCE_DIR}/drivers/sensor/fdc1004)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(tankbee_nrf)

target_sources(app PRIVATE
    src/main.c
    src/tank_sensor.c
    src/tank_level.c
    src/adv_format.c
    src/ble_tank.c
    src/battery.c
)
target_sources_ifdef(CONFIG_TANKBEE_STATUS_LED app PRIVATE src/status_led.c)
