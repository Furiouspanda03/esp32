#pragma once
#include <stdint.h>

/* Heltec WiFi LoRa 32 v3 OLED pins */
#define OLED_I2C_SDA   17
#define OLED_I2C_SCL   18
#define OLED_RST_PIN   21
#define OLED_I2C_ADDR  0x3C
#define OLED_WIDTH     128
#define OLED_HEIGHT    64

void oled_init(void);
void oled_clear(void);
void oled_update(void);

/* row 0-7 (8px per row), col 0-127 */
void oled_print(uint8_t col, uint8_t row, const char *text);
void oled_printf(uint8_t col, uint8_t row, const char *fmt, ...);

/* Called from main loop – rotates status info on bottom line */
void oled_status_tick(void);

/* Draw a horizontal progress bar */
void oled_progress_bar(uint8_t row, uint8_t percent);
