#include <string.h>
#include <stdlib.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "esp_random.h"
#include "auth.h"

static const char *TAG       = "AUTH";
static const char *NVS_NS    = "auth";
static const char *NVS_USER  = "username";
static const char *NVS_PASS  = "password";

#define DEFAULT_USER "admin"
#define DEFAULT_PASS "esp32sec"

static char s_username[32];
static char s_password[64];
static char s_token[AUTH_TOKEN_LEN + 1];
static bool s_token_valid = false;

void auth_init(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t len = sizeof(s_username);
        if (nvs_get_str(h, NVS_USER, s_username, &len) != ESP_OK)
            strlcpy(s_username, DEFAULT_USER, sizeof(s_username));
        len = sizeof(s_password);
        if (nvs_get_str(h, NVS_PASS, s_password, &len) != ESP_OK)
            strlcpy(s_password, DEFAULT_PASS, sizeof(s_password));
        nvs_close(h);
    } else {
        strlcpy(s_username, DEFAULT_USER, sizeof(s_username));
        strlcpy(s_password, DEFAULT_PASS, sizeof(s_password));
    }
    ESP_LOGI(TAG, "Auth ready, user=%s", s_username);
}

bool auth_check(const char *user, const char *pass)
{
    return (strcmp(user, s_username) == 0 && strcmp(pass, s_password) == 0);
}

void auth_generate_token(void)
{
    const char charset[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    for (int i = 0; i < AUTH_TOKEN_LEN; i++)
        s_token[i] = charset[esp_random() % (sizeof(charset) - 1)];
    s_token[AUTH_TOKEN_LEN] = '\0';
    s_token_valid = true;
    ESP_LOGI(TAG, "Session token generated");
}

bool auth_token_valid(const char *token)
{
    return s_token_valid && token && strcmp(token, s_token) == 0;
}

const char *auth_get_token(void)
{
    return s_token_valid ? s_token : NULL;
}

void auth_invalidate_token(void)
{
    s_token_valid = false;
    memset(s_token, 0, sizeof(s_token));
}

void auth_set_credentials(const char *user, const char *pass)
{
    strlcpy(s_username, user, sizeof(s_username));
    strlcpy(s_password, pass, sizeof(s_password));

    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_str(h, NVS_USER, s_username);
        nvs_set_str(h, NVS_PASS, s_password);
        nvs_commit(h);
        nvs_close(h);
        ESP_LOGI(TAG, "Credentials saved");
    }
}
