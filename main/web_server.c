#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "lwip/inet.h"
#include "auth.h"
#include "wifi_scan.h"
#include "packet_sniffer.h"
#include "net_scanner.h"
#include "json_builder.h"

static const char *TAG = "WEB";

/* Embedded web files */
extern const char index_html_start[]     asm("_binary_index_html_start");
extern const char index_html_end[]       asm("_binary_index_html_end");
extern const char dashboard_html_start[] asm("_binary_dashboard_html_start");
extern const char dashboard_html_end[]   asm("_binary_dashboard_html_end");
extern const char style_css_start[]      asm("_binary_style_css_start");
extern const char style_css_end[]        asm("_binary_style_css_end");
extern const char app_js_start[]         asm("_binary_app_js_start");
extern const char app_js_end[]           asm("_binary_app_js_end");

static httpd_handle_t s_server = NULL;

/* ── Helpers ─────────────────────────────────────────────────────────── */
static bool get_cookie_token(httpd_req_t *req, char *buf, size_t len)
{
    char cookies[256] = {0};
    if (httpd_req_get_hdr_value_str(req, "Cookie", cookies, sizeof(cookies)) != ESP_OK)
        return false;
    char *p = strstr(cookies, "token=");
    if (!p) return false;
    p += 6;
    size_t i = 0;
    while (*p && *p != ';' && i < len - 1)
        buf[i++] = *p++;
    buf[i] = '\0';
    return i > 0;
}

static bool is_authed(httpd_req_t *req)
{
    char token[AUTH_TOKEN_LEN + 1] = {0};
    return get_cookie_token(req, token, sizeof(token)) && auth_token_valid(token);
}

static void redirect_login(httpd_req_t *req)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    httpd_resp_send(req, NULL, 0);
}

/* Parse a JSON string value from a flat JSON body (no nesting needed) */
static bool json_get_str(const char *body, const char *key, char *out, size_t outlen)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *p = strstr(body, search);
    if (!p) return false;
    p += strlen(search);
    while (*p == ' ' || *p == ':') p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i < outlen - 1)
        out[i++] = *p++;
    out[i] = '\0';
    return i > 0;
}

static bool json_get_num(const char *body, const char *key, int *out)
{
    char search[64];
    snprintf(search, sizeof(search), "\"%s\"", key);
    const char *p = strstr(body, search);
    if (!p) return false;
    p += strlen(search);
    while (*p == ' ' || *p == ':') p++;
    if (*p < '0' || *p > '9') return false;
    *out = atoi(p);
    return true;
}

/* ── Static file handlers ─────────────────────────────────────────────── */
static esp_err_t handler_root(httpd_req_t *req)
{
    if (is_authed(req)) {
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "/dashboard");
        httpd_resp_send(req, NULL, 0);
        return ESP_OK;
    }
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, index_html_start, index_html_end - index_html_start);
    return ESP_OK;
}

static esp_err_t handler_dashboard(httpd_req_t *req)
{
    if (!is_authed(req)) { redirect_login(req); return ESP_OK; }
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, dashboard_html_start, dashboard_html_end - dashboard_html_start);
    return ESP_OK;
}

static esp_err_t handler_css(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/css");
    httpd_resp_send(req, style_css_start, style_css_end - style_css_start);
    return ESP_OK;
}

static esp_err_t handler_js(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/javascript");
    httpd_resp_send(req, app_js_start, app_js_end - app_js_start);
    return ESP_OK;
}

/* ── POST /api/login ─────────────────────────────────────────────────── */
static esp_err_t handler_login(httpd_req_t *req)
{
    char body[256] = {0};
    int  rd = httpd_req_recv(req, body, sizeof(body) - 1);
    char out[256]; jb_t j = jb_init(out);

    if (rd <= 0) {
        httpd_resp_set_status(req, "400 Bad Request");
        jb_obj_open(&j); jb_str(&j, "error", "no body"); jb_obj_close(&j); jb_finish(&j);
        httpd_resp_set_type(req, "application/json");
        httpd_resp_sendstr(req, out);
        return ESP_OK;
    }
    body[rd] = '\0';

    char user[32] = {0}, pass[64] = {0};
    json_get_str(body, "username", user, sizeof(user));
    json_get_str(body, "password", pass, sizeof(pass));

    jb_obj_open(&j);
    if (auth_check(user, pass)) {
        auth_generate_token();
        char cookie[AUTH_TOKEN_LEN + 32];
        snprintf(cookie, sizeof(cookie), "token=%s; Path=/; HttpOnly", auth_get_token());
        httpd_resp_set_hdr(req, "Set-Cookie", cookie);
        jb_str(&j, "status", "ok");
    } else {
        httpd_resp_set_status(req, "401 Unauthorized");
        jb_str(&j, "error", "Invalid credentials");
    }
    jb_obj_close(&j); jb_finish(&j);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── POST /api/logout ────────────────────────────────────────────────── */
static esp_err_t handler_logout(httpd_req_t *req)
{
    auth_invalidate_token();
    httpd_resp_set_hdr(req, "Set-Cookie", "token=; Path=/; Max-Age=0");
    redirect_login(req);
    return ESP_OK;
}

/* ── GET /api/wifi/scan ──────────────────────────────────────────────── */
static esp_err_t handler_wifi_scan(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }

    wifi_scan_start();
    vTaskDelay(pdMS_TO_TICKS(3000));

    ap_record_t aps[MAX_APS];
    uint16_t n = wifi_scan_get_results(aps, MAX_APS);

    static char out[4096];
    jb_t j = jb_init(out);
    jb_obj_open(&j);
    jb_num(&j, "count", n);
    jb_str(&j, "networks", ""); /* placeholder – replaced below */
    jb_obj_close(&j);

    /* Build manually for array */
    char *p = out;
    p += sprintf(p, "{\"count\":%u,\"networks\":[", n);
    for (uint16_t i = 0; i < n; i++) {
        if (i) *p++ = ',';
        char mac[18];
        snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
                 aps[i].bssid[0], aps[i].bssid[1], aps[i].bssid[2],
                 aps[i].bssid[3], aps[i].bssid[4], aps[i].bssid[5]);
        p += snprintf(p, 256, "{\"ssid\":\"%s\",\"bssid\":\"%s\",\"rssi\":%d,\"channel\":%u,\"auth\":\"%s\"}",
                      aps[i].ssid[0] ? aps[i].ssid : "<hidden>",
                      mac, aps[i].rssi, aps[i].channel,
                      wifi_auth_str(aps[i].authmode));
    }
    p += sprintf(p, "]}");
    *p = '\0';

    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── POST /api/sniffer/start ─────────────────────────────────────────── */
static esp_err_t handler_sniffer_start(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    char body[64] = {0};
    int rd = httpd_req_recv(req, body, sizeof(body)-1);
    int ch = 1;
    if (rd > 0) { body[rd] = '\0'; json_get_num(body, "channel", &ch); }
    sniffer_start((uint8_t)ch);
    char out[128]; jb_t j = jb_init(out);
    jb_obj_open(&j); jb_str(&j,"status","sniffing"); jb_num(&j,"channel",ch); jb_obj_close(&j); jb_finish(&j);
    httpd_resp_set_type(req, "application/json"); httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── POST /api/sniffer/stop ──────────────────────────────────────────── */
static esp_err_t handler_sniffer_stop(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    sniffer_stop();
    char out[128]; jb_t j = jb_init(out);
    jb_obj_open(&j); jb_str(&j,"status","stopped"); jb_num(&j,"total_packets",(long long)g_pkt_count); jb_obj_close(&j); jb_finish(&j);
    httpd_resp_set_type(req, "application/json"); httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── GET /api/sniffer/packets ────────────────────────────────────────── */
static esp_err_t handler_sniffer_packets(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    pkt_record_t recs[32];
    uint16_t n = sniffer_get_records(recs, 32);
    static char out[6144];
    char *p = out;
    p += sprintf(p, "{\"total\":%lu,\"running\":%s,\"packets\":[",
                 (unsigned long)g_pkt_count, sniffer_is_running()?"true":"false");
    for (uint16_t i = 0; i < n; i++) {
        if (i) *p++ = ',';
        char src[18], dst[18];
        snprintf(src,sizeof(src),"%02X:%02X:%02X:%02X:%02X:%02X",
                 recs[i].src[0],recs[i].src[1],recs[i].src[2],
                 recs[i].src[3],recs[i].src[4],recs[i].src[5]);
        snprintf(dst,sizeof(dst),"%02X:%02X:%02X:%02X:%02X:%02X",
                 recs[i].dst[0],recs[i].dst[1],recs[i].dst[2],
                 recs[i].dst[3],recs[i].dst[4],recs[i].dst[5]);
        p += snprintf(p,192,"{\"src\":\"%s\",\"dst\":\"%s\",\"rssi\":%d,\"channel\":%u,\"type\":%u,\"ts\":%lu}",
                      src,dst,recs[i].rssi,recs[i].channel,recs[i].frame_type,
                      (unsigned long)recs[i].timestamp);
    }
    p += sprintf(p, "]}"); *p = '\0';
    httpd_resp_set_type(req, "application/json"); httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── POST /api/netscan/start ─────────────────────────────────────────── */
static esp_err_t handler_netscan_start(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    net_scan_start();
    char out[64]; jb_t j = jb_init(out);
    jb_obj_open(&j); jb_str(&j,"status","scanning"); jb_obj_close(&j); jb_finish(&j);
    httpd_resp_set_type(req, "application/json"); httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── GET /api/netscan/results ────────────────────────────────────────── */
static esp_err_t handler_netscan_results(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    host_record_t hosts[NET_SCAN_MAX_HOSTS];
    uint16_t n = net_scan_get_results(hosts, NET_SCAN_MAX_HOSTS);
    static char out[4096];
    char *p = out;
    p += sprintf(p, "{\"count\":%u,\"running\":%s,\"hosts\":[",
                 n, net_scan_is_running()?"true":"false");
    for (uint16_t i = 0; i < n; i++) {
        if (i) *p++ = ',';
        char ip[16];
        uint32_t ip4 = hosts[i].ip;
        snprintf(ip,sizeof(ip),"%lu.%lu.%lu.%lu",
                 (ip4>>24)&0xFF,(ip4>>16)&0xFF,(ip4>>8)&0xFF,ip4&0xFF);
        p += snprintf(p,128,"{\"ip\":\"%s\",\"hostname\":\"%s\"}",ip,hosts[i].hostname);
    }
    p += sprintf(p,"]}"); *p='\0';
    httpd_resp_set_type(req, "application/json"); httpd_resp_sendstr(req, out);
    return ESP_OK;
}

/* ── POST /api/portscan ──────────────────────────────────────────────── */
static esp_err_t handler_portscan(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    char body[128]={0};
    int rd = httpd_req_recv(req,body,sizeof(body)-1);
    if (rd<=0) { httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Missing body"); return ESP_OK; }
    body[rd]='\0';
    char ip_str[16]={0};
    if (!json_get_str(body,"ip",ip_str,sizeof(ip_str))) {
        httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Missing ip"); return ESP_OK;
    }
    struct in_addr addr; inet_aton(ip_str,&addr);
    port_scan_start(ntohl(addr.s_addr));
    char out[128]; jb_t j = jb_init(out);
    jb_obj_open(&j); jb_str(&j,"status","scanning"); jb_str(&j,"target",ip_str); jb_obj_close(&j); jb_finish(&j);
    httpd_resp_set_type(req,"application/json"); httpd_resp_sendstr(req,out);
    return ESP_OK;
}

/* ── GET /api/portscan/results ───────────────────────────────────────── */
static esp_err_t handler_portscan_results(httpd_req_t *req)
{
    if (!is_authed(req)) { httpd_resp_send_err(req, HTTPD_401_UNAUTHORIZED, "Unauthorized"); return ESP_OK; }
    port_result_t results[PORT_SCAN_MAX_PORTS];
    uint16_t n = port_scan_get_results(results,PORT_SCAN_MAX_PORTS);
    static char out[2048];
    char *p = out;
    p += sprintf(p,"{\"running\":%s,\"open_ports\":[",port_scan_is_running()?"true":"false");
    bool first_open = true;
    for (uint16_t i=0;i<n;i++) {
        if (results[i].open) { if(!first_open)*p++=','; p+=sprintf(p,"%u",results[i].port); first_open=false; }
    }
    p += sprintf(p,"],\"ports\":[");
    for (uint16_t i=0;i<n;i++) {
        if (i)*p++=',';
        p+=snprintf(p,64,"{\"port\":%u,\"open\":%s}",results[i].port,results[i].open?"true":"false");
    }
    p+=sprintf(p,"]}"); *p='\0';
    httpd_resp_set_type(req,"application/json"); httpd_resp_sendstr(req,out);
    return ESP_OK;
}

/* ── Route table ─────────────────────────────────────────────────────── */
static const httpd_uri_t ROUTES[] = {
    {"/",                     HTTP_GET,  handler_root,             NULL},
    {"/dashboard",            HTTP_GET,  handler_dashboard,        NULL},
    {"/style.css",            HTTP_GET,  handler_css,              NULL},
    {"/app.js",               HTTP_GET,  handler_js,               NULL},
    {"/api/login",            HTTP_POST, handler_login,            NULL},
    {"/api/logout",           HTTP_POST, handler_logout,           NULL},
    {"/api/wifi/scan",        HTTP_GET,  handler_wifi_scan,        NULL},
    {"/api/sniffer/start",    HTTP_POST, handler_sniffer_start,    NULL},
    {"/api/sniffer/stop",     HTTP_POST, handler_sniffer_stop,     NULL},
    {"/api/sniffer/packets",  HTTP_GET,  handler_sniffer_packets,  NULL},
    {"/api/netscan/start",    HTTP_POST, handler_netscan_start,    NULL},
    {"/api/netscan/results",  HTTP_GET,  handler_netscan_results,  NULL},
    {"/api/portscan",         HTTP_POST, handler_portscan,         NULL},
    {"/api/portscan/results", HTTP_GET,  handler_portscan_results, NULL},
};

void web_server_start(void)
{
    httpd_config_t cfg    = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers  = 20;
    cfg.stack_size        = 8192;
    cfg.lru_purge_enable  = true;
    ESP_ERROR_CHECK(httpd_start(&s_server, &cfg));
    for (size_t i = 0; i < sizeof(ROUTES)/sizeof(ROUTES[0]); i++)
        httpd_register_uri_handler(s_server, &ROUTES[i]);
    ESP_LOGI(TAG, "Web server started");
}

void web_server_stop(void)
{
    if (s_server) { httpd_stop(s_server); s_server = NULL; }
}
