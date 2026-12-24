/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "system_ui_types.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t system_ui_start(const system_ui_config_t *config);
void system_ui_stop(void);
bool system_ui_is_started(void);

esp_err_t system_ui_show_home(void);
/* Reload immediately or defer until the exclusive display session exits. */
esp_err_t system_ui_reload_home(void);
esp_err_t system_ui_set_callbacks(const system_ui_callbacks_t *callbacks, void *user_ctx);
esp_err_t system_ui_update_network(const system_ui_network_state_t *state);
esp_err_t system_ui_set_activity(bool active);
esp_err_t system_ui_show_task_panel(bool visible);
esp_err_t system_ui_refresh_tasks(void);
void system_ui_click_feedback(void);

/* Optional clock-style button; enabled when CLAW_PATH_DATA/static/ui_button.txt holds a GPIO number. */
esp_err_t system_ui_theme_button_start(void);
/* Optional rotary encoder: A/B GPIOs from ui_encoder.txt, default 12/13. */
esp_err_t system_ui_encoder_start(void);

/* Background memory watchdog: logs internal/PSRAM pool levels every 60 s. */
esp_err_t system_ui_mem_monitor_start(void);
/* Legacy flip-clock theme switch (writes ui_theme.txt and reloads the home screen). */
esp_err_t system_ui_flip_next_theme(void);

/* Conversation view: white background, black text, bubbles with timestamps.
 * Only final answers are shown; reasoning events are ignored. */
esp_err_t system_ui_chat_add_user(const char *text);
esp_err_t system_ui_chat_add_reply(const char *text);
esp_err_t system_ui_chat_page_down(void);
esp_err_t system_ui_chat_page_up(void);
/* Show the LAN management page QR code (auto hides after 30 s). */
esp_err_t system_ui_qr_show(void);
void system_ui_qr_hide(void);
bool system_ui_chat_is_visible(void);
void system_ui_chat_hide(void);

#ifdef __cplusplus
}
#endif
