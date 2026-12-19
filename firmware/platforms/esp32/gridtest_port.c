/* ESP-IDF matrix endpoint; socket owner delegates serialized probing to HAL.
 * Physical probing uses a best-effort software lease, not independent cutoff.
 */
#include "gridtest_port.h"
#include "board.h"
#include "board_hal.h"
#include "app_config.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <errno.h>
#include <fcntl.h>
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "lwip/tcp.h"
#include "cJSON.h"
#include "protocol_engine.h"
#include "frame_guard.h"
#include "discovery.h"
#include "maintenance.h"
#include "self_test.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "runtime_config.h"
#include <math.h>

static const char *const TAG = "gridtest";
static esp_netif_t *station;
static protocol_engine_t protocol;
static runtime_config_t runtime_config;
static void gridtest_service(void);

/* Send all bytes with the socket's finite write timeout; never reuse a failed frame. */
static bool send_text(int socket_fd, const char *text)
{
    size_t remaining = strlen(text);
    const int64_t started_us = esp_timer_get_time();
    while (remaining > 0U)
    {
        if (esp_timer_get_time() - started_us >= APP_SEND_DEADLINE_US) { return false; }
        int sent = send(socket_fd, text, remaining, 0);
        if ((sent < 0) && (errno == EINTR)) { continue; }
        if (sent <= 0) { return false; }
        text += (size_t)sent;
        remaining -= (size_t)sent;
    }
    return true;
}

/* Parse one newline-delimited request without permitting any active probing. */
static bool reply(int socket_fd, const char *frame)
{
    const int64_t started_us = esp_timer_get_time();
    if (!frame_guard_check(frame, strlen(frame)))
    { return send_text(socket_fd, "{\"type\":\"NACK\",\"error\":\"FRAME_INVALID\"}\n"); }
    const char *end = NULL;
    cJSON *request = cJSON_ParseWithOpts(frame, &end, true);
    if (request == NULL) { return send_text(socket_fd, "{\"error\":\"INVALID_JSON\"}\n"); }
    for (const cJSON *key = request->child; key != NULL; key = key->next)
    {
        for (const cJSON *other = key->next; other != NULL; other = other->next)
        {
            if ((key->string != NULL) && (other->string != NULL) && (strcmp(key->string, other->string) == 0))
            { cJSON_Delete(request); return send_text(socket_fd, "{\"type\":\"NACK\",\"error\":\"DUPLICATE_KEY\"}\n"); }
        }
    }
    const cJSON *command = cJSON_GetObjectItemCaseSensitive(request, "cmd");
    char output[APP_FRAME_BYTES];
    int count = 0;
    bool reboot_requested = false;
    const cJSON *sequence_item = cJSON_GetObjectItemCaseSensitive(request, "seq");
    const cJSON *session_item = cJSON_GetObjectItemCaseSensitive(request, "session");
    bool numeric = cJSON_IsNumber(sequence_item) && cJSON_IsNumber(session_item);
    bool ranges = numeric && isfinite(sequence_item->valuedouble) && isfinite(session_item->valuedouble) &&
        (sequence_item->valuedouble >= 1.0) && (sequence_item->valuedouble <= UINT32_MAX) &&
        (session_item->valuedouble >= 1.0) && (session_item->valuedouble <= UINT32_MAX) &&
        (floor(sequence_item->valuedouble) == sequence_item->valuedouble) &&
        (floor(session_item->valuedouble) == session_item->valuedouble);
    bool hello = cJSON_IsString(command) && (strcmp(command->valuestring, "HELLO") == 0);
    if (!cJSON_IsObject(request) || !cJSON_IsString(command) || !ranges || !protocol_engine_accept(&protocol,
            ranges ? (uint32_t)session_item->valuedouble : 0U,
            ranges ? (uint32_t)sequence_item->valuedouble : 0U, hello))
    {
        cJSON_Delete(request);
        return send_text(socket_fd, "{\"type\":\"NACK\",\"error\":\"SESSION_OR_SEQUENCE\"}\n");
    }
    if (!cJSON_IsString(command))
    {
        count = snprintf(output, sizeof(output), "{\"error\":\"CMD_REQUIRED\"}\n");
    }
    else if (hello || (strcmp(command->valuestring, "GET_CAPS") == 0))
    {
        count = snprintf(output, sizeof(output),
            "{\"type\":\"CAPS\",\"board_id\":%d,\"drive_enabled\":true,\"expander\":true,\"servo\":false,\"hardware_cutoff_verified\":false}", APP_BOARD_ID);
    }
    else if (strcmp(command->valuestring, "DRIVE_LOW") == 0)
    {
        const cJSON *pin=cJSON_GetObjectItemCaseSensitive(request,"pin");
        bool valid=cJSON_IsNumber(pin) && isfinite(pin->valuedouble) && pin->valuedouble>=1.0 && pin->valuedouble<=64.0 && floor(pin->valuedouble)==pin->valuedouble;
        bool driven=valid && board_hal_drive((uint8_t)pin->valuedouble);
        count=snprintf(output,sizeof(output),"{\"type\":\"%s\",\"lease_us\":%" PRId64 ",\"active\":%d}",driven?"ACK":"NACK",APP_DRIVE_LEASE_US,board_hal_active());
    }
    else if (strcmp(command->valuestring, "PING") == 0)
    {
        count = snprintf(output, sizeof(output), "{\"type\":\"PONG\",\"active\":%d,\"lid_closed\":%s}",board_hal_active(),board_hal_lid_closed()?"true":"false");
    }
    else if (strcmp(command->valuestring, "SELF_TEST") == 0)
    {
        uint64_t owned = 0U;
        uint64_t all_high = UINT64_MAX;
        uint64_t any_high = 0U;
        bool released = board_hal_release_all();
        for (unsigned sample = 0U; released && (sample < APP_SELF_TEST_SAMPLES); ++sample)
        {
            vTaskDelay(pdMS_TO_TICKS(APP_SELF_TEST_INTERVAL_MS));
            uint64_t high = 0U;
            uint64_t valid = 0U;
            board_hal_sample_t samples[37];
            size_t sampled = board_hal_read(samples,37U,&high,&valid);
            if (sampled==0U) { released=false; break; }
            owned=valid;
            all_high &= high;
            any_high |= high;
        }
        self_test_result_t result = self_test_classify(owned, all_high, any_high);
        const char *status = !released ? "SKIP" :
            ((result.stuck_low | result.intermittent) != 0U ? "FAIL" : "PASS");
        count = snprintf(output, sizeof(output),
            "{\"type\":\"SELF_TEST\",\"status\":\"%s\",\"stuck_low\":\"%016" PRIx64 "\",\"intermittent\":\"%016" PRIx64 "\",\"comparison\":\"released GPIO samples versus HIGH\"}",
            status, result.stuck_low, result.intermittent);
    }
    else if (strcmp(command->valuestring, "READ_ALL") == 0)
    {
        uint64_t valid = 0U;
        uint64_t levels = 0U;
        board_hal_sample_t samples[37];
        int64_t timestamp_us = esp_timer_get_time();
        size_t sample_count = board_hal_read(samples, sizeof(samples)/sizeof(samples[0]), &levels, &valid);
        count = snprintf(output, sizeof(output),
            "{\"type\":\"READ_ALL\",\"board_id\":%d,\"timestamp_us\":%" PRId64 ",\"levels\":\"%016" PRIx64 "\",\"valid\":\"%016" PRIx64 "\",\"count\":%u,\"active\":%d}",
            APP_BOARD_ID,timestamp_us,levels,valid,(unsigned)sample_count,board_hal_active());
    }
    else if ((strcmp(command->valuestring, "RELEASE") == 0) ||
             (strcmp(command->valuestring, "RELEASE_ALL") == 0))
    {
        bool released = board_hal_release_all();
        count = snprintf(output, sizeof(output),
            "{\"type\":\"RELEASE\",\"released\":%s,\"active\":%d}\n", released ? "true" : "false",board_hal_active());
    }
    else if ((strcmp(command->valuestring, "move") == 0) ||
             (strcmp(command->valuestring, "set_pos") == 0) ||
             (strcmp(command->valuestring, "set_dir") == 0) ||
             (strcmp(command->valuestring, "set_mode") == 0) ||
             (strcmp(command->valuestring, "set_rpm") == 0))
    {
        count = snprintf(output, sizeof(output),
            "{\"type\":\"NACK\",\"error\":\"MOTOR_WIRING_AND_CALIBRATION_UNSET\"}");
    }
    else if ((strcmp(command->valuestring, "estop") == 0) || (strcmp(command->valuestring, "E_STOP") == 0))
    {
        bool released = board_hal_release_all();
        count = snprintf(output, sizeof(output),
            "{\"type\":\"%s\",\"motors_enabled\":false,\"direct_released\":%s,\"physical_cutoff_verified\":false}",
            released ? "ACK" : "NACK", released ? "true" : "false");
    }
    else if (strcmp(command->valuestring, "REBOOT") == 0)
    {
        reboot_requested = false;
        count = snprintf(output, sizeof(output), "{\"type\":\"%s\",\"direct_released\":%s}",
            reboot_requested ? "ACK" : "NACK", reboot_requested ? "true" : "false");
    }
    else
    {
        count = snprintf(output, sizeof(output),
            "{\"type\":\"NACK\",\"error\":\"COMMISSIONING_READ_ONLY\",\"armed\":false}\n");
    }
    cJSON_Delete(request);
    if ((count <= 0) || ((size_t)count >= sizeof(output))) { return false; }
    while ((count > 0) && ((output[count-1] == '\n') || (output[count-1] == '\r'))) { output[--count] = '\0'; }
    char envelope[APP_FRAME_BYTES + 256U];
    int length = snprintf(envelope, sizeof(envelope),
        "{\"session\":%" PRIu32 ",\"seq\":%" PRIu32 ",\"latency_us\":%" PRId64 ",\"response\":%s}\n",
        protocol.session, protocol.last_sequence, esp_timer_get_time()-started_us, output);
    bool sent = (length > 0) && ((size_t)length < sizeof(envelope)) && send_text(socket_fd, envelope);
    if (reboot_requested) { esp_restart(); }
    return sent;
}

/* Poll switches in the socket-owner task; uint32 millisecond subtraction supports wrap.
 * Debounce intervals are below 2^31 ms. Reconnection republishes initial stable state.
 */
static bool publish_lid(int socket_fd, bool *initialized, unsigned *candidate,
                        unsigned *stable, uint32_t *changed_ms)
{
#if APP_BOARD_ID == 1
    unsigned raw = (gpio_get_level(APP_SWITCH1_GPIO) == 0 ? 1U : 0U) |
                   (gpio_get_level(APP_SWITCH2_GPIO) == 0 ? 2U : 0U);
    uint32_t now_ms = (uint32_t)((uint64_t)esp_timer_get_time()/1000U);
    if (raw != *candidate) { *candidate = raw; *changed_ms = now_ms; }
    if (((uint32_t)(now_ms - *changed_ms) >= APP_DEBOUNCE_MS) &&
        (!*initialized || (*stable != raw)))
    {
        char output[128];
        *stable = raw;
        *initialized = true;
        int count = snprintf(output, sizeof(output),
            "{\"type\":\"LID_EVENT\",\"switch1_closed\":%s,\"switch2_closed\":%s}\n",
            (raw & 1U) != 0U ? "true" : "false", (raw & 2U) != 0U ? "true" : "false");
        return (count > 0) && ((size_t)count < sizeof(output)) && send_text(socket_fd, output);
    }
#else
    (void)socket_fd; (void)initialized; (void)candidate; (void)stable; (void)changed_ms;
#endif
    return true;
}

/* Bounded framing handles fragmented/coalesced input; oversized frames close connection. */
static void serve_connection(int socket_fd)
{
    protocol_engine_begin(&protocol, esp_random());
    char session_frame[96];
    int session_length = snprintf(session_frame, sizeof(session_frame),
        "{\"type\":\"SESSION\",\"session\":%" PRIu32 "}\n", protocol.session);
    if ((session_length <= 0) || ((size_t)session_length >= sizeof(session_frame)) ||
        !send_text(socket_fd, session_frame)) { return; }
    char frame[APP_FRAME_BYTES];
    size_t used = 0U;
    char hello[256];
    uint64_t owned = 0U;
    for (size_t i = 0U; i < sizeof(board_probes)/sizeof(board_probes[0]); ++i)
    { if (board_probes[i].owner==APP_BOARD_ID) { owned |= UINT64_C(1) << (board_probes[i].channel - 1U); } }
    int count = snprintf(hello, sizeof(hello),
        "{\"type\":\"HELLO\",\"protocol\":1,\"board_id\":%d,\"owned\":\"%016" PRIx64 "\",\"armed\":false,\"mode\":\"SOFTWARE_LEASE\",\"expansion\":true,\"servo\":false}\n", APP_BOARD_ID, owned);
    if ((count <= 0) || ((size_t)count >= sizeof(hello)) || !send_text(socket_fd, hello)) { return; }
    bool initialized = false;
    unsigned candidate = 0U;
    unsigned stable = 0U;
    uint32_t changed_ms = (uint32_t)((uint64_t)esp_timer_get_time()/1000U);
    uint64_t diagnostic_us = 0U;
    int64_t last_frame_us = esp_timer_get_time();
    int64_t frame_started_us = 0;
    for (;;)
    {
        int64_t session_now_us = esp_timer_get_time();
        if ((session_now_us-last_frame_us > APP_SESSION_IDLE_US) ||
            ((used > 0U) && (session_now_us-frame_started_us > APP_FRAME_DEADLINE_US))) { return; }
        if (esp_task_wdt_reset() != ESP_OK) { ESP_LOGE(TAG, "TWDT reset failed"); break; }
        uint64_t now_us = (uint64_t)esp_timer_get_time();
        if (now_us - diagnostic_us >= APP_DIAGNOSTIC_PERIOD_US)
        {
            diagnostic_us = now_us;
            wifi_ap_record_t access_point;
            if (esp_wifi_sta_get_ap_info(&access_point) == ESP_OK)
            {
                ESP_LOGI(TAG, "RSSI=%d dBm heap=%" PRIu32 " stack_margin=%u",
                    access_point.rssi, esp_get_free_heap_size(), (unsigned)uxTaskGetStackHighWaterMark(NULL));
            }
        }
        if (!publish_lid(socket_fd, &initialized, &candidate, &stable, &changed_ms)) { return; }
        char byte;
        int received = recv(socket_fd, &byte, 1U, 0);
        if (received == 0) { return; }
        if (received < 0)
        {
            if ((errno == EAGAIN) || (errno == EWOULDBLOCK) || (errno == EINTR)) { continue; }
            return;
        }
        if (byte == '\0') { return; }
        if (byte == '\n')
        {
            frame[used] = '\0';
            uint32_t previous_sequence = protocol.last_sequence;
            if (!reply(socket_fd, frame)) { return; }
            if (protocol.last_sequence != previous_sequence) { last_frame_us = esp_timer_get_time(); }
            used = 0U;
        }
        else
        {
            if (used >= sizeof(frame)-1U) { return; }
            if (used == 0U) { frame_started_us = esp_timer_get_time(); }
            frame[used++] = byte;
        }
    }
}

/* Scope TWDT subscription to a connected session, including all early-exit paths. */
static void serve(int socket_fd)
{
    esp_err_t status = esp_task_wdt_status(NULL);
    if (status == ESP_ERR_INVALID_STATE)
    {
        esp_task_wdt_config_t config = {.timeout_ms = APP_WATCHDOG_MS, .idle_core_mask = 0U, .trigger_panic = true};
        if (esp_task_wdt_init(&config) != ESP_OK) { ESP_LOGE(TAG, "TWDT init failed"); return; }
    }
    bool subscribed_here = esp_task_wdt_status(NULL) != ESP_OK;
    if (subscribed_here && (esp_task_wdt_add(NULL) != ESP_OK)) { ESP_LOGE(TAG, "TWDT add failed"); return; }
    serve_connection(socket_fd);
    if (subscribed_here && (esp_task_wdt_delete(NULL) != ESP_OK)) { ESP_LOGE(TAG, "TWDT remove failed"); }
}

/* Establish TCP using a finite nonblocking connect; restore original descriptor mode. */
static bool connect_bounded(int socket_fd, const struct sockaddr_in *address)
{
    int flags = fcntl(socket_fd, F_GETFL, 0);
    if ((flags < 0) || (fcntl(socket_fd, F_SETFL, flags | O_NONBLOCK) < 0)) { return false; }
    int result = connect(socket_fd, (const struct sockaddr *)address, sizeof(*address));
    bool connected = result == 0;
    if (!connected && (errno == EINPROGRESS))
    {
        fd_set writable;
        FD_ZERO(&writable);
        FD_SET(socket_fd, &writable);
        struct timeval timeout = {.tv_sec = APP_CONNECT_TIMEOUT_S, .tv_usec = 0};
        result = select(socket_fd+1, NULL, &writable, NULL, &timeout);
        int socket_error = 0;
        socklen_t length = sizeof(socket_error);
        connected = (result > 0) &&
            (getsockopt(socket_fd, SOL_SOCKET, SO_ERROR, &socket_error, &length) == 0) &&
            (socket_error == 0);
    }
    return (fcntl(socket_fd, F_SETFL, flags) == 0) && connected;
}

/* Own network buffers on a deliberately budgeted worker stack rather than app_main. */
static void gridtest_worker(void *argument)
{
    (void)argument;
    gridtest_service();
    vTaskDelete(NULL);
}

void gridtest_port_run(void)
{
    if (xTaskCreate(gridtest_worker, "gridtest", APP_NETWORK_STACK_BYTES, NULL, APP_NETWORK_PRIORITY, NULL) != pdPASS)
    { ESP_LOGE(TAG, "Network task creation failed; outputs not enabled"); }
}

/* Initialize safe direct inputs before connecting the network; called exactly once. */
static void gridtest_service(void)
{
    if (!board_hal_init()) { ESP_LOGE(TAG, "Probe/expander initialization failed"); return; }
#if APP_BOARD_ID == 1
    gpio_config_t switches = {
        .pin_bit_mask = (UINT64_C(1)<<APP_SWITCH1_GPIO) | (UINT64_C(1)<<APP_SWITCH2_GPIO),
        .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE
    };
    if (gpio_config(&switches) != ESP_OK) { ESP_LOGE(TAG, "Switch initialization failed"); return; }
    const gpio_num_t outputs[] = {APP_RED_GPIO, APP_GREEN_GPIO, APP_BUZZER_GPIO};
    for (size_t i = 0U; i < sizeof(outputs)/sizeof(outputs[0]); ++i)
    {
        if ((gpio_set_level(outputs[i], 0) != ESP_OK) ||
            (gpio_set_direction(outputs[i], GPIO_MODE_OUTPUT) != ESP_OK))
        { ESP_LOGE(TAG, "Inactive output initialization failed"); return; }
    }
#endif
    ESP_LOGW(TAG, "U%d physical matrix enabled; software lease only, motors/servo disabled", APP_BOARD_ID);
    if (nvs_flash_init() != ESP_OK) { ESP_LOGE(TAG, "NVS init failed; no automatic erase"); return; }
    if (!maintenance_start()) { ESP_LOGE(TAG, "USB maintenance unavailable"); }
    if (!runtime_config_load(&runtime_config)) { ESP_LOGE(TAG, "Invalid NVS configuration"); return; }
    if (runtime_config.board_id != APP_BOARD_ID)
    { ESP_LOGE(TAG, "NVS role differs from compiled wiring; refusing network startup"); return; }
    if (esp_netif_init() != ESP_OK) { ESP_LOGE(TAG, "Netif init failed"); return; }
    esp_err_t error = esp_event_loop_create_default();
    if ((error != ESP_OK) && (error != ESP_ERR_INVALID_STATE)) { ESP_LOGE(TAG, "Event init failed"); return; }
    station = esp_netif_create_default_wifi_sta();
    if (station == NULL) { ESP_LOGE(TAG, "Station allocation failed"); return; }
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&init) != ESP_OK) { ESP_LOGE(TAG, "Wi-Fi init failed"); return; }
    wifi_config_t config = {0};
    if ((strlen(runtime_config.ssid) > sizeof(config.sta.ssid)) ||
        (strlen(runtime_config.password) >= sizeof(config.sta.password)))
    { ESP_LOGE(TAG, "Credentials exceed station limits"); return; }
    memcpy(config.sta.ssid, runtime_config.ssid, strlen(runtime_config.ssid));
    memcpy(config.sta.password, runtime_config.password, strlen(runtime_config.password));
    config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    if ((esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) ||
        (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) ||
        (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) ||
        (esp_wifi_start() != ESP_OK)) { ESP_LOGE(TAG, "Station start failed"); return; }
    uint32_t reconnect_ms = APP_RECONNECT_MS;
    for (;;)
    {
        wifi_ap_record_t access_point;
        if (esp_wifi_sta_get_ap_info(&access_point) != ESP_OK)
        {
            error = esp_wifi_connect();
            if (error != ESP_OK) { ESP_LOGW(TAG, "Connect request: %s", esp_err_to_name(error)); }
        }
        esp_netif_ip_info_t info;
        if ((esp_netif_get_ip_info(station, &info) == ESP_OK) && (info.ip.addr != 0U))
        {
            struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons(runtime_config.server_port)};
            char discovered_ip[16];
            uint16_t discovered_port = runtime_config.server_port;
            bool discovered = discovery_find(discovered_ip, sizeof(discovered_ip), &discovered_port);
            if (APP_DISCOVERY_REQUIRED && !discovered)
            {
                vTaskDelay(pdMS_TO_TICKS(reconnect_ms));
                reconnect_ms = reconnect_ms >= APP_RECONNECT_MAX_MS/2U ? APP_RECONNECT_MAX_MS : reconnect_ms*2U;
                continue;
            }
            address.sin_addr.s_addr = inet_addr(discovered ? discovered_ip : runtime_config.server_ip);
            address.sin_port = htons(discovered_port);
            int socket_fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (socket_fd >= 0)
            {
                struct timeval read_timeout = {.tv_sec = 0, .tv_usec = APP_POLL_MS * 1000U};
                struct timeval write_timeout = {.tv_sec = 1, .tv_usec = 0};
                int enabled = 1;
                int keep_idle = APP_KEEPALIVE_IDLE_S;
                int keep_interval = APP_KEEPALIVE_INTERVAL_S;
                int keep_count = APP_KEEPALIVE_COUNT;
                bool configured = (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &read_timeout, sizeof(read_timeout)) == 0) &&
                    (setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO, &write_timeout, sizeof(write_timeout)) == 0) &&
                    (setsockopt(socket_fd, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled)) == 0) &&
                    (setsockopt(socket_fd, SOL_SOCKET, SO_KEEPALIVE, &enabled, sizeof(enabled)) == 0) &&
                    (setsockopt(socket_fd, IPPROTO_TCP, TCP_KEEPIDLE, &keep_idle, sizeof(keep_idle)) == 0) &&
                    (setsockopt(socket_fd, IPPROTO_TCP, TCP_KEEPINTVL, &keep_interval, sizeof(keep_interval)) == 0) &&
                    (setsockopt(socket_fd, IPPROTO_TCP, TCP_KEEPCNT, &keep_count, sizeof(keep_count)) == 0);
                if (configured && connect_bounded(socket_fd, &address))
                {
                    reconnect_ms = APP_RECONNECT_MS;
                    ESP_LOGI(TAG, "TCP connected; DHCP address=" IPSTR, IP2STR(&info.ip));
                    serve(socket_fd);
                    if (!board_hal_release_all())
                    {
                        ESP_LOGE(TAG, "Disconnect release failed");
                        if (close(socket_fd) != 0) { ESP_LOGE(TAG, "Socket cleanup failed"); }
                        return;
                    }
                }
                if (close(socket_fd) != 0) { ESP_LOGW(TAG, "Socket close failed"); }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(reconnect_ms + (esp_random() % APP_RECONNECT_JITTER_MS)));
        reconnect_ms = reconnect_ms >= APP_RECONNECT_MAX_MS/2U ? APP_RECONNECT_MAX_MS : reconnect_ms*2U;
    }
}
