#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "driver/gpio.h"

#include "oled.h"
#include "wifi_scan.h"
#include "web_server.h"
#include "auth.h"

static const char *TAG = "MAIN";

/* Heltec WiFi LoRa 32 v3 – Vext pin powers OLED and LoRa peripherals */
#define VEXT_PIN    36

static void vext_power_on(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << VEXT_PIN),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&cfg);
    gpio_set_level(VEXT_PIN, 0); /* LOW = Vext ON on Heltec v3 */
    vTaskDelay(pdMS_TO_TICKS(100));
}

void app_main(void)
{
    /* NVS – required by WiFi driver */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* System event loop */
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* TCP/IP stack */
    ESP_ERROR_CHECK(esp_netif_init());

    /* Power on external peripherals (OLED) */
    vext_power_on();

    /* OLED */
    oled_init();
    oled_clear();
    oled_print(0, 0, "ESP32 SecTool");
    oled_print(0, 2, "Booting...");
    oled_update();

    /* Auth module (loads/saves credentials from NVS) */
    auth_init();

    /* WiFi – start in AP+STA dual mode */
    wifi_init();

    oled_clear();
    oled_print(0, 0, "ESP32 SecTool");
    oled_print(0, 2, "WiFi AP Ready");

    char ip_line[22];
    snprintf(ip_line, sizeof(ip_line), "IP: 192.168.4.1");
    oled_print(0, 4, ip_line);
    oled_update();

    /* HTTP web server */
    web_server_start();

    ESP_LOGI(TAG, "ESP32 Security Tool started");
    ESP_LOGI(TAG, "Connect to AP: ESP32-SecTool");
    ESP_LOGI(TAG, "Open http://192.168.4.1");

    /* OLED status loop */
    while (1) {
        oled_status_tick();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
