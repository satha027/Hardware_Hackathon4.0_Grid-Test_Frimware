/* NVS network configuration uses one blob so partial field updates cannot mix roles. */
#include "runtime_config.h"
#include "app_config.h"
#include <string.h>
#include "nvs.h"
#include "lwip/inet.h"

/* Require terminated strings and a usable IPv4 endpoint before storing credentials. */
static bool config_valid(const runtime_config_t *config)
{
    if (config == NULL) { return false; }
    bool terminated = (memchr(config->ssid, '\0', sizeof(config->ssid)) != NULL) &&
        (memchr(config->password, '\0', sizeof(config->password)) != NULL) &&
        (memchr(config->server_ip, '\0', sizeof(config->server_ip)) != NULL);
    if (!terminated) { return false; }
    struct in_addr address;
    return (config->board_id >= 1U) && (config->board_id <= 3U) &&
        (config->server_port != 0U) && (config->ssid[0] != '\0') &&
        (strlen(config->password) >= 8U) && (strlen(config->password) <= 63U) &&
        (inet_pton(AF_INET, config->server_ip, &address) == 1) &&
        (address.s_addr != INADDR_ANY) && (address.s_addr != INADDR_NONE) &&
        ((ntohl(address.s_addr) >> 24U) != 127U) &&
        ((ntohl(address.s_addr) >> 24U) != 0U) &&
        ((ntohl(address.s_addr) >> 28U) < 14U);
}
bool runtime_config_load(runtime_config_t *config)
{
    if (config == NULL) { return false; }
    runtime_config_t defaults = {
        .ssid = APP_WIFI_SSID, .password = APP_WIFI_PASSWORD,
        .server_ip = APP_SERVER_FALLBACK, .server_port = APP_SERVER_PORT,
        .board_id = APP_BOARD_ID
    };
    nvs_handle_t handle;
    esp_err_t error = nvs_open("gridtest", NVS_READONLY, &handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) { *config = defaults; return config_valid(config); }
    if (error != ESP_OK) { return false; }
    size_t size = sizeof(*config);
    error = nvs_get_blob(handle, "config_v1", config, &size);
    nvs_close(handle);
    if (error == ESP_ERR_NVS_NOT_FOUND) { *config = defaults; return config_valid(config); }
    return (error == ESP_OK) && (size == sizeof(*config)) && config_valid(config);
}
bool runtime_config_save(const runtime_config_t *config)
{
    if (!config_valid(config)) { return false; }
    nvs_handle_t handle;
    if (nvs_open("gridtest", NVS_READWRITE, &handle) != ESP_OK) { return false; }
    esp_err_t error = nvs_set_blob(handle, "config_v1", config, sizeof(*config));
    if (error == ESP_OK) { error = nvs_commit(handle); }
    nvs_close(handle);
    return error == ESP_OK;
}
