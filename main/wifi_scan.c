#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_mac.h"
#include "lwip/ip4_addr.h"
#include "wifi_scan.h"

static const char *TAG = "WIFI";

uint16_t g_scan_count = 0;

static esp_netif_t *s_ap_netif  = NULL;
static esp_netif_t *s_sta_netif = NULL;

static ap_record_t s_results[MAX_APS];

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    if (base == WIFI_EVENT) {
        switch (id) {
            case WIFI_EVENT_SCAN_DONE:
                ESP_LOGI(TAG, "Scan complete");
                uint16_t n = MAX_APS;
                wifi_ap_record_t raw[MAX_APS];
                if (esp_wifi_scan_get_ap_records(&n, raw) == ESP_OK) {
                    g_scan_count = n;
                    for (uint16_t i = 0; i < n; i++) {
                        strlcpy(s_results[i].ssid, (char *)raw[i].ssid,
                                sizeof(s_results[i].ssid));
                        memcpy(s_results[i].bssid, raw[i].bssid, 6);
                        s_results[i].rssi     = raw[i].rssi;
                        s_results[i].channel  = raw[i].primary;
                        s_results[i].authmode = raw[i].authmode;
                    }
                }
                break;
            case WIFI_EVENT_AP_STACONNECTED: {
                wifi_event_ap_staconnected_t *ev = data;
                ESP_LOGI(TAG, "Station connected: " MACSTR, MAC2STR(ev->mac));
                break;
            }
            case WIFI_EVENT_AP_STADISCONNECTED: {
                wifi_event_ap_stadisconnected_t *ev = data;
                ESP_LOGI(TAG, "Station disconnected: " MACSTR, MAC2STR(ev->mac));
                break;
            }
        }
    }
}

void wifi_init(void)
{
    s_ap_netif  = esp_netif_create_default_wifi_ap();
    s_sta_netif = esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event_handler, NULL, NULL));

    /* AP config – open an access point so users can connect to the web UI */
    wifi_config_t ap_cfg = {
        .ap = {
            .ssid            = "ESP32-SecTool",
            .ssid_len        = 14,
            .channel         = 6,
            .password        = "sectools1",
            .max_connection  = 4,
            .authmode        = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg.required = false,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "AP started: SSID=ESP32-SecTool  pass=sectools1");

    /* Kick off an initial scan */
    wifi_scan_start();
}

void wifi_scan_start(void)
{
    wifi_scan_config_t scan_cfg = {
        .ssid        = NULL,
        .bssid       = NULL,
        .channel     = 0,
        .show_hidden = true,
        .scan_type   = WIFI_SCAN_TYPE_ACTIVE,
    };
    esp_wifi_scan_start(&scan_cfg, false); /* non-blocking */
    ESP_LOGI(TAG, "WiFi scan started");
}

uint16_t wifi_scan_get_results(ap_record_t *out, uint16_t max)
{
    uint16_t n = (g_scan_count < max) ? g_scan_count : max;
    memcpy(out, s_results, n * sizeof(ap_record_t));
    return n;
}

const char *wifi_auth_str(wifi_auth_mode_t mode)
{
    switch (mode) {
        case WIFI_AUTH_OPEN:          return "OPEN";
        case WIFI_AUTH_WEP:           return "WEP";
        case WIFI_AUTH_WPA_PSK:       return "WPA";
        case WIFI_AUTH_WPA2_PSK:      return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:  return "WPA/2";
        case WIFI_AUTH_WPA3_PSK:      return "WPA3";
        default:                      return "???";
    }
}
