# SPDX-FileCopyrightText: 2026 Hajo Harms
# SPDX-License-Identifier: MIT
#
# FDC1004-Treiber als Zephyr-Modul

if(CONFIG_FDC1004)
  zephyr_include_directories(include)
  zephyr_library()
  zephyr_library_sources(fdc1004.c)
endif()
