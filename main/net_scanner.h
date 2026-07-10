#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_netif.h"

#define NET_SCAN_MAX_HOSTS  64
#define PORT_SCAN_MAX_PORTS 32

typedef struct {
    uint32_t ip;       /* host byte order */
    uint8_t  mac[6];
    char     hostname[32];
    bool     alive;
} host_record_t;

typedef struct {
    uint16_t port;
    bool     open;
} port_result_t;

/* Scan the /24 subnet of the current STA connection */
void net_scan_start(void);
uint16_t net_scan_get_results(host_record_t *out, uint16_t max);
bool net_scan_is_running(void);

/* Scan common ports on a single IP */
void port_scan_start(uint32_t target_ip);
uint16_t port_scan_get_results(port_result_t *out, uint16_t max);
bool port_scan_is_running(void);
