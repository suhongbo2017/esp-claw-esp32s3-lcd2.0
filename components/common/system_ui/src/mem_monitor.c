/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "system_ui_private.h"

#include <stdio.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* Lightweight memory watchdog.
 *
 * Logs the pools that actually constrain new features every minute:
 *   - internal SRAM free + largest contiguous block (TLS handshakes need ~40 KB
 *     contiguous internal RAM, so the largest block matters more than the total)
 *   - PSRAM free
 * A warning is emitted when the internal pool drops below the configured floor.
 */

#define MEM_MONITOR_PERIOD_MS (60 * 1000)
#define MEM_MONITOR_WARN_INTERNAL_FREE (50 * 1024)
#define MEM_MONITOR_WARN_LARGEST_BLOCK (40 * 1024)
#define MEM_MONITOR_TASK_STACK 3072
#define MEM_MONITOR_TASK_PRIO 2

static void mem_monitor_task(void *arg)
{
    (void)arg;
    for (;;) {
        size_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        size_t int_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        size_t int_min = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
        size_t psram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        size_t total_free = esp_get_free_heap_size();

        if (int_free < MEM_MONITOR_WARN_INTERNAL_FREE ||
                int_largest < MEM_MONITOR_WARN_LARGEST_BLOCK) {
            ESP_LOGW(SYSTEM_UI_TAG,
                     "mem: LOW internal free=%u largest=%u min=%u psram=%u total=%u",
                     (unsigned)int_free, (unsigned)int_largest, (unsigned)int_min,
                     (unsigned)psram_free, (unsigned)total_free);
        } else {
            ESP_LOGI(SYSTEM_UI_TAG,
                     "mem: internal free=%u largest=%u min=%u psram=%u total=%u",
                     (unsigned)int_free, (unsigned)int_largest, (unsigned)int_min,
                     (unsigned)psram_free, (unsigned)total_free);
        }
        vTaskDelay(pdMS_TO_TICKS(MEM_MONITOR_PERIOD_MS));
    }
}

esp_err_t system_ui_mem_monitor_start(void)
{
    static bool started;
    if (started) {
        return ESP_OK;
    }
    if (xTaskCreate(mem_monitor_task, "mem_monitor", MEM_MONITOR_TASK_STACK, NULL,
                    MEM_MONITOR_TASK_PRIO, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    started = true;
    ESP_LOGI(SYSTEM_UI_TAG, "memory monitor started (60s period)");
    return ESP_OK;
}
