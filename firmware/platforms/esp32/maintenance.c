/* Local USB CLI, intentionally read-only except explicit application-NVS reset/reboot. */
#include "maintenance.h"
#include "app_config.h"
#include "runtime_config.h"
#include <stdio.h>
#include <string.h>
#include "driver/usb_serial_jtag.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "nvs.h"

/** @brief Writes a bounded local response; timeout is reported to the caller. */
static bool cli_write(const char *text)
{
    size_t length = strlen(text);
    int written = usb_serial_jtag_write_bytes(text, length, pdMS_TO_TICKS(100));
    return (written >= 0) && ((size_t)written == length);
}

/** @brief Processes one complete CLI line without enabling any uncommissioned outputs. */
static bool cli_command(const char *line)
{
    if (strcmp(line, "help") == 0)
    { return cli_write("help status get_nvs reset_nvs CONFIRM reboot\nHardware tests remain INHIBITED until commissioning.\n"); }
    if (strcmp(line, "status") == 0)
    {
        char output[128];
        int length = snprintf(output, sizeof(output), "role=%d mode=READ_ONLY motors=INHIBITED heap=%lu\n", APP_BOARD_ID, (unsigned long)esp_get_free_heap_size());
        return (length > 0) && ((size_t)length < sizeof(output)) && cli_write(output);
    }
    if (strcmp(line, "get_nvs") == 0)
    {
        runtime_config_t config;
        bool valid = runtime_config_load(&config);
        return cli_write(valid ? "config=VALID credentials=REDACTED position=UNREFERENCED\n" : "config=INVALID\n");
    }
    if (strcmp(line, "reset_nvs CONFIRM") == 0)
    {
        nvs_handle_t handle;
        esp_err_t error = nvs_open("gridtest", NVS_READWRITE, &handle);
        if (error == ESP_OK)
        {
            error = nvs_erase_all(handle);
            if (error == ESP_OK) { error = nvs_commit(handle); }
            nvs_close(handle);
        }
        return cli_write(error == ESP_OK ? "application namespace reset; reboot required\n" : "ERROR NVS_RESET_FAILED\n");
    }
    if (strcmp(line, "reboot") == 0)
    {
        bool sent = cli_write("rebooting; all actuator backends inhibited\n");
        esp_restart();
        return sent;
    }
    if (strcmp(line, "reset_nvs") == 0) { return cli_write("repeat reset_nvs CONFIRM to erase application settings only\n"); }
    return cli_write("ERROR UNSUPPORTED_OR_UNCOMMISSIONED: no physical test performed\n");
}

/** @brief Collects bounded USB lines; overflow discards the entire line until newline. */
static void cli_task(void *argument)
{
    (void)argument;
    char line[128];
    size_t used = 0U;
    bool overflow = false;
    for (;;)
    {
        char byte;
        int received = usb_serial_jtag_read_bytes(&byte, 1U, pdMS_TO_TICKS(100));
        if (received <= 0) { continue; }
        if (byte == '\r') { continue; }
        if (byte == '\n')
        {
            line[used] = '\0';
            bool sent = overflow ? cli_write("ERROR LINE_TOO_LONG\n") : cli_command(line);
            if (!sent) { vTaskDelay(pdMS_TO_TICKS(100)); }
            used = 0U;
            overflow = false;
        }
        else if ((byte == '\0') || (used >= sizeof(line)-1U)) { overflow = true; }
        else if (!overflow) { line[used++] = byte; }
    }
}

bool maintenance_start(void)
{
    if (!usb_serial_jtag_is_driver_installed())
    {
        usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
        if (usb_serial_jtag_driver_install(&config) != ESP_OK) { return false; }
    }
    return xTaskCreate(cli_task, "maintenance", APP_CLI_STACK_BYTES, NULL, APP_CLI_PRIORITY, NULL) == pdPASS;
}
