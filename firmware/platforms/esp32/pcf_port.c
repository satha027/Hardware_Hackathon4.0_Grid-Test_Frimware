/* PCF8574 backend: synchronous bounded I2C, only expected identities are written. */
#include "pcf_port.h"
#include "app_config.h"
#include <stddef.h>
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t devices[3];
static bool initialized;

/** @brief Retry idempotent latch write; never retry activation after ambiguous release. */
static bool write_byte(unsigned index, uint8_t value)
{
    for (unsigned retry=0U; retry<APP_I2C_RETRIES; ++retry)
    {
        if (devices[index] != NULL && i2c_master_transmit(devices[index], &value, 1U, APP_I2C_TIMEOUT_MS)==ESP_OK) { return true; }
        ESP_LOGW("pcf", "H%u write retry=%u", index+1U, retry+1U);
        if (bus!=NULL && i2c_master_bus_reset(bus)!=ESP_OK) { return false; }
    }
    return false;
}
bool pcf_port_release(void)
{
    bool success=true;
    for (unsigned i=0U;i<3U;++i) { if (!write_byte(i,UINT8_MAX)) { success=false; } }
    return success;
}
bool pcf_port_read(uint8_t values[3])
{
    if (values==NULL) { return false; }
    for (unsigned i=0U;i<3U;++i)
    {
        bool success=false;
        for (unsigned retry=0U;retry<APP_I2C_RETRIES;++retry)
        {
            if (devices[i]!=NULL && i2c_master_receive(devices[i],&values[i],1U,APP_I2C_TIMEOUT_MS)==ESP_OK)
            { success=true; break; }
        }
        if (!success) { return false; }
    }
    return true;
}
bool pcf_port_drive(uint8_t device,uint8_t bit)
{
    if (device<1U || device>3U || bit>7U || bit==3U) { return false; }
    uint8_t value=(uint8_t)(UINT8_MAX ^ (1U<<bit));
    if (!write_byte((unsigned)device-1U,value)) { return false; }
    uint8_t observed=UINT8_MAX;
    return i2c_master_receive(devices[device-1U],&observed,1U,APP_I2C_TIMEOUT_MS)==ESP_OK &&
        (observed & (1U<<bit))==0U;
}
bool pcf_port_init(void)
{
    if (bus!=NULL) { return initialized && pcf_port_release(); }
    i2c_master_bus_config_t config={.i2c_port=-1,.sda_io_num=APP_I2C_SDA_GPIO,
        .scl_io_num=APP_I2C_SCL_GPIO,.clk_source=I2C_CLK_SRC_DEFAULT,.glitch_ignore_cnt=7};
    if (i2c_new_master_bus(&config,&bus)!=ESP_OK) { return false; }
    bool found[128]={false};
    /* Full legal-address sweep distinguishes wrong straps from absent/dead bus. */
    for (uint16_t address=8U;address<120U;++address)
    {
        esp_err_t error=i2c_master_probe(bus,address,APP_I2C_TIMEOUT_MS);
        if (error==ESP_OK) { found[address]=true; ESP_LOGI("pcf","ACK 0x%02x",(unsigned)address); }
    }
    const uint8_t candidates[3][2]={{0x26,0x3e},{0x25,0x3d},{0x27,0x3f}};
    bool success=true;
    for (unsigned i=0U;i<3U;++i)
    {
        if (found[candidates[i][0]]==found[candidates[i][1]]) { success=false; continue; }
        uint8_t address=found[candidates[i][0]]?candidates[i][0]:candidates[i][1];
        i2c_device_config_t device={.dev_addr_length=I2C_ADDR_BIT_LEN_7,
            .device_address=address,.scl_speed_hz=APP_I2C_HZ};
        if (i2c_master_bus_add_device(bus,&device,&devices[i])!=ESP_OK) { success=false; }
    }
    bool released=pcf_port_release();
    initialized=success && released;
    return initialized;
}

/** @brief Detach bus then issue nine open-drain clocks and a STOP; no push-pull HIGH. */
bool pcf_port_recover(void)
{
    initialized=false;
    for (unsigned i=0U;i<3U;++i)
    {
        if (devices[i]!=NULL)
        {
            if (i2c_master_bus_rm_device(devices[i])!=ESP_OK) { return false; }
            devices[i]=NULL;
        }
    }
    if (bus!=NULL)
    {
        if (i2c_del_master_bus(bus)!=ESP_OK) { return false; }
        bus=NULL;
    }
    gpio_config_t pins={.pin_bit_mask=(UINT64_C(1)<<APP_I2C_SDA_GPIO)|(UINT64_C(1)<<APP_I2C_SCL_GPIO),
        .mode=GPIO_MODE_INPUT_OUTPUT_OD,.pull_up_en=GPIO_PULLUP_DISABLE,
        .pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
    if (gpio_set_level(APP_I2C_SDA_GPIO,1)!=ESP_OK || gpio_set_level(APP_I2C_SCL_GPIO,1)!=ESP_OK ||
        gpio_config(&pins)!=ESP_OK) { return false; }
    bool success=true;
    for (unsigned pulse=0U;pulse<9U;++pulse)
    {
        if (gpio_set_level(APP_I2C_SCL_GPIO,0)!=ESP_OK) { success=false; break; }
        esp_rom_delay_us(APP_I2C_RECOVERY_HALF_US);
        if (gpio_set_level(APP_I2C_SCL_GPIO,1)!=ESP_OK) { success=false; break; }
        esp_rom_delay_us(APP_I2C_RECOVERY_HALF_US);
        if (gpio_get_level(APP_I2C_SCL_GPIO)==0) { success=false; break; }
    }
    if (gpio_set_level(APP_I2C_SCL_GPIO,0)!=ESP_OK || gpio_set_level(APP_I2C_SDA_GPIO,0)!=ESP_OK) { success=false; }
    esp_rom_delay_us(APP_I2C_RECOVERY_HALF_US);
    if (gpio_set_level(APP_I2C_SCL_GPIO,1)!=ESP_OK) { success=false; }
    esp_rom_delay_us(APP_I2C_RECOVERY_HALF_US);
    if (gpio_set_level(APP_I2C_SDA_GPIO,1)!=ESP_OK) { success=false; }
    esp_rom_delay_us(APP_I2C_RECOVERY_HALF_US);
    if (gpio_get_level(APP_I2C_SCL_GPIO)==0 || gpio_get_level(APP_I2C_SDA_GPIO)==0) { success=false; }
    return success && pcf_port_init();
}
