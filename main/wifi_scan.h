#pragma once
#include <stdint.h>
#include "esp_wifi_types.h"

#define MAX_APS 32

typedef struct {
    char     ssid[33];
    uint8_t  bssid[6];
    int8_t   rssi;
    uint8_t  channel;
    wifi_auth_mode_t authmode;
} ap_record_t;

/* Globals read by oled.c status ticker */
extern uint16_t g_scan_count;

void wifi_init(void);
void wifi_scan_start(void);
uint16_t wifi_scan_get_results(ap_record_t *out, uint16_t max);

/* Convert auth mode to short string */
const char *wifi_auth_str(wifi_auth_mode_t mode);
