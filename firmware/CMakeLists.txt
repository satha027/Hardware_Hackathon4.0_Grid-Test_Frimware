idf_component_register(
    SRCS "app/app.c" "platforms/esp32/entry.c" "platforms/esp32/gridtest_port.c"
         "modules/protocol_engine.c" "modules/self_test.c" "modules/motion.c" "modules/frame_guard.c" "platforms/esp32/runtime_config.c" "platforms/esp32/board_hal.c" "platforms/esp32/pcf_port.c" "platforms/esp32/discovery.c" "platforms/esp32/maintenance.c"
    INCLUDE_DIRS "app" "interfaces" "configs" "bsp" "modules"
    REQUIRES esp_driver_i2c esp_driver_usb_serial_jtag esp_driver_gpio esp_wifi esp_netif esp_event esp_timer nvs_flash json lwip)
