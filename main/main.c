/*
 * auto-pit - well pump automation firmware (ESP32-C3 SuperMini).
 *
 * Hello world: blinks the on-board blue LED and logs over USB.
 */
#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "auto-pit";

/* On-board LED of the ESP32-C3 SuperMini: GPIO8, active LOW. */
#define LED_GPIO        GPIO_NUM_8
#define LED_ON_LEVEL    0
#define BLINK_PERIOD_MS 500

static void led_init(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    gpio_set_level(LED_GPIO, !LED_ON_LEVEL);
}

static void led_set(bool on)
{
    gpio_set_level(LED_GPIO, on ? LED_ON_LEVEL : !LED_ON_LEVEL);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Hello world from ESP32-C3 SuperMini!");
    led_init();

    bool on = false;
    while (true) {
        on = !on;
        led_set(on);
        ESP_LOGI(TAG, "LED %s", on ? "ON" : "OFF");
        vTaskDelay(pdMS_TO_TICKS(BLINK_PERIOD_MS));
    }
}
