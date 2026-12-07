#include "nrf_radio.h"
#include "latency.h"
#include "FreeRTOS.h"
#include "task.h"

/* Live expressions for a debugger, including when the UART CLI is busy. */
volatile bool radio_ready;
volatile uint32_t radio_tx_count;
volatile uint32_t radio_error_count;

void radio_task(void *argument)
{
    static const uint8_t message[] = "helloy world";
    TaskHandle_t uartTask = (TaskHandle_t)argument;
    bool board_ready = false;
    vTaskDelay(pdMS_TO_TICKS(110));
    while (!bench_network_ready())
        vTaskDelay(pdMS_TO_TICKS(1));
    latency_start();
    for (;;) {
        if (!board_ready)
            board_ready = radio_board_init();
        if (board_ready && !radio_ready)
            radio_ready = radio_init();
        if (!latency_poll()) {
            vTaskDelay(pdMS_TO_TICKS(1));
            continue;
        }
        bool sent = radio_ready && radio_transmit(message, sizeof(message) - 1);
        latency_finish(sent);
        if (sent) {
            ++radio_tx_count;
            xTaskNotifyGive(uartTask);
        } else {
            radio_ready = false;
            ++radio_error_count;
        }

    }
}
