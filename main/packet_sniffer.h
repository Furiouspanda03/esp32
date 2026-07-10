#pragma once
#include <stdint.h>
#include <stdbool.h>

#define SNIFFER_MAX_RECORDS 64

typedef struct {
    uint8_t  src[6];
    uint8_t  dst[6];
    uint8_t  channel;
    int8_t   rssi;
    uint16_t frame_type; /* 802.11 frame control field */
    uint32_t timestamp;
} pkt_record_t;

extern uint32_t g_pkt_count;

void   sniffer_start(uint8_t channel);
void   sniffer_stop(void);
bool   sniffer_is_running(void);
uint32_t sniffer_get_count(void);
uint16_t sniffer_get_records(pkt_record_t *out, uint16_t max);
