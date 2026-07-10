#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "packet_sniffer.h"

static const char *TAG = "SNIFFER";

uint32_t g_pkt_count = 0;

static pkt_record_t s_records[SNIFFER_MAX_RECORDS];
static uint16_t     s_rec_head = 0;
static bool         s_running  = false;

/* 802.11 radiotap + MAC header – minimal layout */
typedef struct __attribute__((packed)) {
    uint8_t  it_rev;
    uint8_t  it_pad;
    uint16_t it_len;
    uint32_t it_present;
} radiotap_hdr_t;

typedef struct __attribute__((packed)) {
    uint16_t frame_ctrl;
    uint16_t duration;
    uint8_t  addr1[6];
    uint8_t  addr2[6];
    uint8_t  addr3[6];
    uint16_t seq_ctrl;
} ieee80211_mac_hdr_t;

static void sniffer_cb(void *buf, wifi_promiscuous_pkt_type_t type)
{
    if (!s_running) return;

    const wifi_promiscuous_pkt_t *pkt = buf;
    const uint8_t *payload = pkt->payload;
    int len = pkt->rx_ctrl.sig_len;

    g_pkt_count++;

    if (len < (int)(sizeof(radiotap_hdr_t) + sizeof(ieee80211_mac_hdr_t)))
        return;

    const radiotap_hdr_t *rt = (const radiotap_hdr_t *)payload;
    int rt_len = rt->it_len;
    if (rt_len + (int)sizeof(ieee80211_mac_hdr_t) > len) return;

    const ieee80211_mac_hdr_t *mac =
        (const ieee80211_mac_hdr_t *)(payload + rt_len);

    pkt_record_t *rec = &s_records[s_rec_head % SNIFFER_MAX_RECORDS];
    memcpy(rec->src,       mac->addr2, 6);
    memcpy(rec->dst,       mac->addr1, 6);
    rec->channel    = pkt->rx_ctrl.channel;
    rec->rssi       = pkt->rx_ctrl.rssi;
    rec->frame_type = mac->frame_ctrl;
    rec->timestamp  = (uint32_t)(esp_timer_get_time() / 1000); /* ms */
    s_rec_head++;
}

void sniffer_start(uint8_t channel)
{
    if (s_running) sniffer_stop();

    esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);

    wifi_promiscuous_filter_t filt = {
        .filter_mask = WIFI_PROMIS_FILTER_MASK_ALL,
    };
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous_rx_cb(sniffer_cb);
    esp_wifi_set_promiscuous(true);

    s_running  = true;
    g_pkt_count = 0;
    s_rec_head  = 0;
    ESP_LOGI(TAG, "Sniffer started on ch%u", channel);
}

void sniffer_stop(void)
{
    if (!s_running) return;
    esp_wifi_set_promiscuous(false);
    s_running = false;
    ESP_LOGI(TAG, "Sniffer stopped. Total packets: %lu", (unsigned long)g_pkt_count);
}

bool sniffer_is_running(void)
{
    return s_running;
}

uint32_t sniffer_get_count(void)
{
    return g_pkt_count;
}

uint16_t sniffer_get_records(pkt_record_t *out, uint16_t max)
{
    uint16_t total = (s_rec_head < SNIFFER_MAX_RECORDS) ? s_rec_head : SNIFFER_MAX_RECORDS;
    uint16_t n = (total < max) ? total : max;
    /* copy most recent n records */
    uint16_t start = (s_rec_head >= n) ? (s_rec_head - n) : 0;
    for (uint16_t i = 0; i < n; i++)
        out[i] = s_records[(start + i) % SNIFFER_MAX_RECORDS];
    return n;
}
