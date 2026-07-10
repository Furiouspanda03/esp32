#include <string.h>
#include <errno.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "net_scanner.h"

static const char *TAG = "NETSCAN";

/* Common ports to probe */
static const uint16_t COMMON_PORTS[] = {
    21, 22, 23, 25, 53, 80, 110, 123, 135, 139,
    143, 443, 445, 3306, 3389, 5900, 8080, 8443
};
#define NUM_COMMON_PORTS (sizeof(COMMON_PORTS) / sizeof(COMMON_PORTS[0]))

static host_record_t s_hosts[NET_SCAN_MAX_HOSTS];
static uint16_t      s_host_count  = 0;
static bool          s_net_running = false;

static port_result_t s_ports[PORT_SCAN_MAX_PORTS];
static uint16_t      s_port_count  = 0;
static bool          s_port_running = false;

/* ── TCP connect probe ─────────────────────────────────────────────── */
static bool tcp_probe(uint32_t ip_hbo, uint16_t port, int timeout_ms)
{
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;

    struct timeval tv = { .tv_sec = timeout_ms / 1000,
                          .tv_usec = (timeout_ms % 1000) * 1000 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    /* Set non-blocking for connect timeout */
    int flags = fcntl(sock, F_GETFL, 0);
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port   = htons(port),
        .sin_addr.s_addr = htonl(ip_hbo),
    };

    connect(sock, (struct sockaddr *)&addr, sizeof(addr));

    fd_set wset;
    FD_ZERO(&wset);
    FD_SET(sock, &wset);

    bool open = false;
    int sel = select(sock + 1, NULL, &wset, NULL, &tv);
    if (sel > 0) {
        int err = 0;
        socklen_t len = sizeof(err);
        getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len);
        open = (err == 0);
    }

    close(sock);
    return open;
}

/* ── ICMP ping via raw socket ──────────────────────────────────────── */
static bool icmp_ping(uint32_t ip_hbo)
{
    /* Simplified: use TCP probe on port 80 or 443 as liveness check.
       Raw ICMP requires elevated privileges and complex checksum code.
       TCP SYN on port 80/443/22 covers most live hosts. */
    if (tcp_probe(ip_hbo, 80,  300)) return true;
    if (tcp_probe(ip_hbo, 443, 300)) return true;
    if (tcp_probe(ip_hbo, 22,  300)) return true;
    return false;
}

/* ── Network sweep task ─────────────────────────────────────────────── */
static void net_scan_task(void *arg)
{
    uint32_t base_ip = (uint32_t)(uintptr_t)arg;

    s_host_count = 0;
    ESP_LOGI(TAG, "Sweeping subnet %lu.%lu.%lu.0/24",
             (base_ip >> 24) & 0xFF,
             (base_ip >> 16) & 0xFF,
             (base_ip >>  8) & 0xFF);

    for (uint32_t host = 1; host <= 254 && s_host_count < NET_SCAN_MAX_HOSTS; host++) {
        uint32_t ip = (base_ip & 0xFFFFFF00) | host;

        if (icmp_ping(ip)) {
            host_record_t *rec = &s_hosts[s_host_count++];
            rec->ip    = ip;
            rec->alive = true;
            memset(rec->mac, 0, 6);

            /* Build IP string as hostname label */
            snprintf(rec->hostname, sizeof(rec->hostname), "%lu.%lu.%lu.%lu",
                     (ip >> 24) & 0xFF, (ip >> 16) & 0xFF,
                     (ip >>  8) & 0xFF,  ip & 0xFF);

            ESP_LOGI(TAG, "Host alive: %s", rec->hostname);
        }
    }

    ESP_LOGI(TAG, "Sweep done, %u hosts found", s_host_count);
    s_net_running = false;
    vTaskDelete(NULL);
}

void net_scan_start(void)
{
    if (s_net_running) return;

    /* Get STA IP to derive subnet */
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (!sta) {
        ESP_LOGW(TAG, "STA not connected");
        return;
    }

    esp_netif_ip_info_t info;
    if (esp_netif_get_ip_info(sta, &info) != ESP_OK) return;

    uint32_t base = ntohl(info.ip.addr);
    s_net_running = true;

    xTaskCreate(net_scan_task, "net_scan", 4096, (void *)(uintptr_t)base, 5, NULL);
}

uint16_t net_scan_get_results(host_record_t *out, uint16_t max)
{
    uint16_t n = (s_host_count < max) ? s_host_count : max;
    memcpy(out, s_hosts, n * sizeof(host_record_t));
    return n;
}

bool net_scan_is_running(void) { return s_net_running; }

/* ── Port scan task ─────────────────────────────────────────────────── */
static void port_scan_task(void *arg)
{
    uint32_t ip = (uint32_t)(uintptr_t)arg;
    s_port_count = 0;

    ESP_LOGI(TAG, "Port scanning %lu.%lu.%lu.%lu",
             (ip >> 24) & 0xFF, (ip >> 16) & 0xFF,
             (ip >>  8) & 0xFF,  ip & 0xFF);

    for (size_t i = 0; i < NUM_COMMON_PORTS && s_port_count < PORT_SCAN_MAX_PORTS; i++) {
        bool open = tcp_probe(ip, COMMON_PORTS[i], 500);
        s_ports[s_port_count].port = COMMON_PORTS[i];
        s_ports[s_port_count].open = open;
        s_port_count++;
        if (open)
            ESP_LOGI(TAG, "  Port %u: OPEN", COMMON_PORTS[i]);
    }

    ESP_LOGI(TAG, "Port scan done");
    s_port_running = false;
    vTaskDelete(NULL);
}

void port_scan_start(uint32_t target_ip)
{
    if (s_port_running) return;
    s_port_running = true;
    xTaskCreate(port_scan_task, "port_scan", 4096,
                (void *)(uintptr_t)target_ip, 5, NULL);
}

uint16_t port_scan_get_results(port_result_t *out, uint16_t max)
{
    uint16_t n = (s_port_count < max) ? s_port_count : max;
    memcpy(out, s_ports, n * sizeof(port_result_t));
    return n;
}

bool port_scan_is_running(void) { return s_port_running; }
