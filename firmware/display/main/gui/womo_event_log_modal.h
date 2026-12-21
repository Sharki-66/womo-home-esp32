/*
 * SPDX-FileCopyrightText: 2025-2026 Hajo Harms
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * womo_event_log_modal.h – Fenster „Meldungen“ (langer Druck auf die Statuszeile)
 * Zeigt das Protokoll aus womo_event_log, neueste zuerst. Nur aus dem LVGL-Task.
 */
#pragma once

#include "lvgl.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void womo_event_log_modal_show(lv_obj_t *parent);
void womo_event_log_modal_close(void);
bool womo_event_log_modal_is_open(void);

#ifdef __cplusplus
}
#endif
