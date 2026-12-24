/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "claw_paths.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"

/* Clock style switch button.
 *
 * Enabled only when CLAW_PATH_DATA/static/ui_button.txt contains a GPIO number.
 * The pin is read as active-low with the internal pull-up (wire the button
 * between the GPIO and GND). Each short press cycles the ten clock styles;
 * long press opens the QR page. */

#define THEME_BUTTON_FILE_REL "static/ui_button.txt"
#define THEME_BUTTON_POLL_MS 20
#define THEME_BUTTON_DEBOUNCE 3      /* consecutive samples */
#define BUTTON_LONG_PRESS_MS 1000    /* hold to open the QR page */

static TaskHandle_t s_button_task;
static int s_button_gpio = -1;

static esp_err_t theme_button_read_pin(int *out_pin)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[16] = {0};
    FILE *fp;

    *out_pin = -1;
    ESP_RETURN_ON_ERROR(claw_paths_join(CLAW_PATH_DATA, THEME_BUTTON_FILE_REL, path, sizeof(path)),
                        SYSTEM_UI_TAG, "button path failed");
    fp = fopen(path, "rb");
    if (!fp) {
        return ESP_ERR_NOT_FOUND;
    }
    if (fread(buf, 1, sizeof(buf) - 1, fp) <= 0) {
        fclose(fp);
        return ESP_ERR_INVALID_SIZE;
    }
    fclose(fp);
    int pin = atoi(buf);
    if (pin < 0 || pin > 48) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_pin = pin;
    return ESP_OK;
}

static void theme_button_task(void *arg)
{
    (void)arg;
    int stable = 1;
    int count = 0;
    int held_ms = 0;
    bool long_fired = false;

    while (true) {
        int level = gpio_get_level(s_button_gpio);
        if (level == stable) {
            count = 0;
        } else if (++count >= THEME_BUTTON_DEBOUNCE) {
            stable = level;
            count = 0;
            if (level == 0) {
                /* pressed (active low) */
                held_ms = 0;
                long_fired = false;
            } else if (!long_fired) {
                /* released: short press actions */
                ESP_LOGI(SYSTEM_UI_TAG, "button short press (%d ms)", held_ms);
                if (system_ui_chat_is_visible()) {
                    (void)system_ui_chat_page_down();
                } else if (system_ui_qr_is_visible()) {
                    system_ui_qr_hide();
                } else if (system_ui_clock_style_cycle(1) != ESP_OK) {
                    ESP_LOGW(SYSTEM_UI_TAG, "clock style switch failed");
                }
            }
        }

        /* long press while still held */
        if (stable == 0 && !long_fired) {
            held_ms += THEME_BUTTON_POLL_MS;
            if (held_ms >= BUTTON_LONG_PRESS_MS) {
                long_fired = true;
                ESP_LOGI(SYSTEM_UI_TAG, "button long press -> qr view");
                if (system_ui_qr_show() != ESP_OK) {
                    ESP_LOGW(SYSTEM_UI_TAG, "qr show failed");
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(THEME_BUTTON_POLL_MS));
    }
}

esp_err_t system_ui_theme_button_start(void)
{
    int pin = -1;
    esp_err_t err = theme_button_read_pin(&pin);
    if (err != ESP_OK) {
        ESP_LOGI(SYSTEM_UI_TAG, "theme button disabled (%s)", esp_err_to_name(err));
        return ESP_OK;
    }
    if (s_button_task) {
        return ESP_OK;
    }
    s_button_gpio = pin;

    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&cfg), SYSTEM_UI_TAG, "button gpio config failed");

    if (xTaskCreate(theme_button_task, "theme_button", 3072, NULL, 4, &s_button_task) != pdPASS) {
        s_button_task = NULL;
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(SYSTEM_UI_TAG, "theme button on GPIO%d", pin);
    return ESP_OK;
}
