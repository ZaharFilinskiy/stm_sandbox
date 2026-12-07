#include "latency.h"
#include "stm32h7xx_hal.h"

/* Timer runs at APB1 timer clock (64 MHz), including during task switches. */
#define PERIOD 32000000U
volatile struct latency_sample latency_samples[2 * samples_per_mode];
volatile uint32_t latency_count, latency_missed;
static uint32_t deadline;
static bool measuring;
static volatile uint32_t workload = 1;

void latency_start(void)
{
    __HAL_RCC_TIM5_CLK_ENABLE();
    TIM5->CR1 = 0;
    TIM5->PSC = 0;
    TIM5->ARR = UINT32_MAX;
    TIM5->EGR = TIM_EGR_UG;
    deadline = PERIOD;
    TIM5->CCR1 = deadline;
    TIM5->SR = 0;
    TIM5->CR1 = TIM_CR1_CEN;
}

bool latency_poll(void)
{
    if (latency_count >= 2 * samples_per_mode || !(TIM5->SR & TIM_SR_CC1IF))
        return false;
    uint32_t observed = TIM5->CNT;
    latency_samples[latency_count].event = deadline;
    latency_samples[latency_count].observed = observed;
    do {
        deadline += PERIOD;
        if ((int32_t)(deadline - observed) > 0)
            break;
        ++latency_missed;
    } while (true);
    TIM5->CCR1 = deadline;
    TIM5->SR = ~TIM_SR_CC1IF;
    measuring = true;
    return true;
}

void latency_spi_start(void)
{
    if (measuring) {
        latency_samples[latency_count].spi_start = TIM5->CNT;
        measuring = false;
    }
}

void latency_finish(bool sent)
{
    measuring = false;
    latency_samples[latency_count].sent = sent;
    ++latency_count;
}

/* 4 ms of integer work every 13 ms, in the network processing context. */
void latency_load(void)
{
    static uint32_t last;
    if (latency_count < samples_per_mode || latency_count >= 2 * samples_per_mode)
        return;
    uint32_t now = TIM5->CNT;
    if (now - last < 832000U)
        return;
    last = now;
    do {
        workload = workload * 1664525U + 1013904223U;
    } while (TIM5->CNT - now < 256000U);
}
