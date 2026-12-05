/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "claw_paths.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"

/* Rotary encoder (incremental, A/B quadrature).
 *
 * Enabled only when CLAW_PATH_DATA/static/ui_encoder.txt contains "A B" GPIO
 * numbers (optional third token "1" inverts the direction). Both pins are
 * inputs with internal pull-ups; the encoder common pin goes to GND. The push
 * switch is wired in parallel with the existing ui_button.txt button.
 *
 * Mapping:
 *   chat view : rotate up -> page up, rotate down -> page down
 *   flip clock: rotate up -> previous theme, rotate down -> next theme
 *   QR view   : ignored
 */

#define ENCODER_FILE_REL "static/ui_encoder.txt"
#define ENCODER_SAMPLE_US 1000
#define ENCODER_STEPS_PER_DETENT 4

typedef struct {
    int pin_a;
    int pin_b;
    bool invert;
    int style;
} encoder_config_t;

static TaskHandle_t s_encoder_task;
static QueueHandle_t s_encoder_queue;
static esp_timer_handle_t s_encoder_timer;
static encoder_config_t s_encoder_cfg;
static int s_encoder_prev;
static int s_encoder_accumulator;

/* Quadrature transition table indexed by (previous << 2) | current. */
static const int8_t s_quad_step[16] = {
    0, -1, 1, 0,
    1, 0, 0, -1,
    -1, 0, 0, 1,
    0, 1, -1, 0,
};

static esp_err_t encoder_read_config(encoder_config_t *out)
{
    char path[SYSTEM_UI_PATH_MAX] = {0};
    char buf[24] = {0};
    FILE *fp;
    int a = -1;
    int b = -1;
    int inv = 0;

    ESP_RETURN_ON_ERROR(claw_paths_join(CLAW_PATH_DATA, ENCODER_FILE_REL, path, sizeof(path)),
                        SYSTEM_UI_TAG, "encoder path failed");
    fp = fopen(path, "rb");
    if (!fp) {
        /* Wired default for this terminal build; override with ui_encoder.txt. */
        out->pin_a = 12;
        out->pin_b = 13;
        out->invert = false;
        return ESP_OK;
    }
    if (fread(buf, 1, sizeof(buf) - 1, fp) <= 0) {
        fclose(fp);
        return ESP_ERR_INVALID_SIZE;
    }
    fclose(fp);

    if (sscanf(buf, "%d %d %d", &a, &b, &inv) < 2) {
        return ESP_ERR_INVALID_ARG;
    }
    if (a < 0 || a > 48 || b < 0 || b > 48 || a == b) {
        return ESP_ERR_INVALID_ARG;
    }

    out->pin_a = a;
    out->pin_b = b;
    out->invert = (inv != 0);
    return ESP_OK;
}

static void encoder_apply_step(int direction)
{
    if (system_ui_chat_is_visible()) {
        if (direction > 0) {
            (void)system_ui_chat_page_down();
        } else {
            (void)system_ui_chat_page_up();
        }
        return;
    }
    if (system_ui_qr_is_visible()) {
        return;
    }
    if (s_encoder_cfg.style != 1 && s_encoder_cfg.style != 2) {
        return;
    }
    if (direction > 0) {
        (void)system_ui_flip_next_theme();
    } else {
        (void)system_ui_flip_prev_theme();
    }
}

static void encoder_sample_cb(void *arg)
{
    (void)arg;
    int current = (gpio_get_level(s_encoder_cfg.pin_a) << 1) | gpio_get_level(s_encoder_cfg.pin_b);
    if (current == s_encoder_prev) {
        return;
    }

    int step = s_quad_step[(s_encoder_prev << 2) | current];
    s_encoder_prev = current;
    if (s_encoder_cfg.invert) {
        step = -step;
    }
    s_encoder_accumulator += step;

    int8_t direction = 0;
    while (s_encoder_accumulator >= ENCODER_STEPS_PER_DETENT) {
        s_encoder_accumulator -= ENCODER_STEPS_PER_DETENT;
        direction = 1;
        (void)xQueueSend(s_encoder_queue, &direction, 0);
    }
    while (s_encoder_accumulator <= -ENCODER_STEPS_PER_DETENT) {
        s_encoder_accumulator += ENCODER_STEPS_PER_DETENT;
        direction = -1;
        (void)xQueueSend(s_encoder_queue, &direction, 0);
    }
}

static void encoder_task(void *arg)
{
    (void)arg;
    int8_t direction = 0;

    while (xQueueReceive(s_encoder_queue, &direction, portMAX_DELAY) == pdTRUE) {
        encoder_apply_step(direction);
    }
}

esp_err_t system_ui_encoder_start(void)
{
    esp_err_t err;

    if (s_encoder_task) {
        return ESP_OK;
    }

    err = encoder_read_config(&s_encoder_cfg);
    if (err != ESP_OK) {
        ESP_LOGI(SYSTEM_UI_TAG, "encoder disabled (%s)", esp_err_to_name(err));
        return ESP_OK;
    }

    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << s_encoder_cfg.pin_a) | (1ULL << s_encoder_cfg.pin_b),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&cfg), SYSTEM_UI_TAG, "encoder gpio config failed");

    s_encoder_cfg.style = system_ui_flip_style_from_disk();
    s_encoder_prev = (gpio_get_level(s_encoder_cfg.pin_a) << 1) | gpio_get_level(s_encoder_cfg.pin_b);
    s_encoder_accumulator = 0;

    s_encoder_queue = xQueueCreate(8, sizeof(int8_t));
    ESP_RETURN_ON_FALSE(s_encoder_queue, ESP_ERR_NO_MEM, SYSTEM_UI_TAG, "encoder queue failed");

    const esp_timer_create_args_t timer_args = {
        .callback = encoder_sample_cb,
        .name = "ui_encoder",
    };
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer_args, &s_encoder_timer), SYSTEM_UI_TAG,
                        "encoder timer create failed");
    ESP_RETURN_ON_ERROR(esp_timer_start_periodic(s_encoder_timer, ENCODER_SAMPLE_US), SYSTEM_UI_TAG,
                        "encoder timer start failed");

    ESP_LOGI(SYSTEM_UI_TAG, "encoder on GPIO%d/GPIO%d%s",
             s_encoder_cfg.pin_a, s_encoder_cfg.pin_b, s_encoder_cfg.invert ? " (inverted)" : "");

    if (xTaskCreate(encoder_task, "ui_encoder", 3072, NULL, 4, &s_encoder_task) != pdPASS) {
        s_encoder_task = NULL;
        esp_timer_stop(s_encoder_timer);
        esp_timer_delete(s_encoder_timer);
        s_encoder_timer = NULL;
        vQueueDelete(s_encoder_queue);
        s_encoder_queue = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
