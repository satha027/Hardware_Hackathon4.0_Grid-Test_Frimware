/* Serialized physical probe backend; release task progresses independently of sockets. */
#include "board_hal.h"
#include "board.h"
#include "pcf_port.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "esp_log.h"
static SemaphoreHandle_t lock;
static bool ready;
static bool fault;
static uint8_t active;
static int64_t deadline_us;

/** @brief Release every direct GPIO and all U2 expander latches under owner lock. */
static bool release_locked(void)
{
    bool success=true;
    for (size_t i=0U;i<64U;++i)
    {
        const board_probe_t *probe=&board_probes[i];
        if (probe->owner!=APP_BOARD_ID || probe->expander!=0U) { continue; }
        gpio_config_t config={.pin_bit_mask=UINT64_C(1)<<probe->gpio,.mode=GPIO_MODE_INPUT,
            .pull_up_en=GPIO_PULLUP_ENABLE,.pull_down_en=GPIO_PULLDOWN_DISABLE,.intr_type=GPIO_INTR_DISABLE};
        if (gpio_config(&config)!=ESP_OK) { success=false; }
    }
    if (APP_BOARD_ID==2 && ready && !pcf_port_release())
    {
        success=false;
        /* Recovery can be lengthy; no new driver is authorized during this lock. */
        if (pcf_port_recover()) { ESP_LOGW("probe","Bus recovered; explicit release required"); }
        else { ESP_LOGE("probe","Bus recovery failed; release uncertain"); }
    }
    active=0U;
    fault=!success;
    return success;
}

/** @brief Poll software drive expiry independently; never renew a deadline. */
static void lease_task(void *argument)
{
    (void)argument;
    for (;;)
    {
        if (xSemaphoreTake(lock,pdMS_TO_TICKS(APP_HAL_LOCK_MS))==pdTRUE)
        {
            if (active!=0U && (esp_timer_get_time()>=deadline_us || (APP_BOARD_ID==1 && !board_hal_lid_closed())))
            {
                if (!release_locked()) { ESP_LOGE("probe","Lease release uncertain"); }
            }
            xSemaphoreGive(lock);
        }
        vTaskDelay(1);
    }
}
bool board_hal_init(void)
{
    board_assert_unique(); board_assert_channels();
    if (lock!=NULL) { return ready; }
    lock=xSemaphoreCreateMutex();
    if (lock==NULL) { return false; }
    /* GPIOs release first even when an I2C device is missing. */
    bool direct_released=release_locked();
    bool expanded=APP_BOARD_ID!=2 || pcf_port_init();
    ready=expanded && direct_released;
    bool released=release_locked();
    ready=ready && released;
    if (xTaskCreate(lease_task,"probe_lease",APP_LEASE_STACK_BYTES,NULL,APP_LEASE_PRIORITY,NULL)!=pdPASS)
    { ready=false; fault=true; }
    return ready;
}
bool board_hal_release_all(void)
{
    if (lock==NULL || xSemaphoreTake(lock,pdMS_TO_TICKS(APP_HAL_LOCK_MS))!=pdTRUE) { return false; }
    bool success=release_locked();
    xSemaphoreGive(lock);
    return success;
}
bool board_hal_drive(uint8_t pin)
{
    if (pin<1U || pin>64U || lock==NULL) { return false; }
    if (xSemaphoreTake(lock,pdMS_TO_TICKS(APP_HAL_LOCK_MS))!=pdTRUE) { return false; }
    const board_probe_t *probe=&board_probes[pin-1U];
    bool success=ready && !fault && active==0U && probe->owner==APP_BOARD_ID &&
        (APP_BOARD_ID!=1 || board_hal_lid_closed());
    if (success) { success=release_locked(); }
    if (success)
    {
        deadline_us=esp_timer_get_time()+APP_DRIVE_LEASE_US;
        active=pin;
        if (probe->expander!=0U) { success=pcf_port_drive(probe->expander,probe->gpio); }
        else
        {
            success=gpio_set_level((gpio_num_t)probe->gpio,0)==ESP_OK &&
                gpio_set_direction((gpio_num_t)probe->gpio,GPIO_MODE_OUTPUT_OD)==ESP_OK;
            if (success) { success=gpio_get_level((gpio_num_t)probe->gpio)==0; }
        }
        if (!success || esp_timer_get_time()>=deadline_us)
        { success=false; if (!release_locked()) { fault=true; } }
    }
    xSemaphoreGive(lock);
    return success;
}
size_t board_hal_read(board_hal_sample_t *samples,size_t capacity,uint64_t *levels,uint64_t *valid)
{
    if (levels==NULL || valid==NULL) { return 0U; }
    *levels=0U; *valid=0U;
    if (samples==NULL || capacity<37U || lock==NULL ||
        xSemaphoreTake(lock,pdMS_TO_TICKS(APP_HAL_LOCK_MS))!=pdTRUE) { return 0U; }
    uint8_t ports[3]={0U};
    bool success=ready && !fault;
    if (success && APP_BOARD_ID==2) { success=pcf_port_read(ports); }
    size_t count=0U;
    if (success)
    {
        for (size_t i=0U;i<64U;++i)
        {
            const board_probe_t *probe=&board_probes[i];
            if (probe->owner!=APP_BOARD_ID) { continue; }
            bool high=probe->expander==0U ? gpio_get_level((gpio_num_t)probe->gpio)!=0 :
                (ports[probe->expander-1U] & (1U<<probe->gpio))!=0U;
            samples[count++]=(board_hal_sample_t){probe->channel,probe->gpio,high};
            uint64_t bit=UINT64_C(1)<<(probe->channel-1U);
            *valid|=bit; if (high) { *levels|=bit; }
        }
    }
    else { if (!release_locked()) { fault=true; } }
    xSemaphoreGive(lock);
    return count;
}
bool board_hal_lid_closed(void)
{
    return APP_BOARD_ID==1 && gpio_get_level(APP_SWITCH1_GPIO)==0 && gpio_get_level(APP_SWITCH2_GPIO)==0;
}

int board_hal_active(void)
{
    if (lock==NULL || xSemaphoreTake(lock,pdMS_TO_TICKS(APP_HAL_LOCK_MS))!=pdTRUE) { return -1; }
    int result=fault ? -1 : (int)active;
    xSemaphoreGive(lock);
    return result;
}
