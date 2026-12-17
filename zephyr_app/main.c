#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include "latency.h"
#include "nrf_radio.h"

void bench_board_init(void);
void bench_network_init(void);
void bench_network_step(void);
void bench_uart_step(void);
void app_cli_radio_message(void);
void USART3_IRQHandler(void);
void TIM2_IRQHandler(void);
void DMA2_Stream0_IRQHandler(void);
void DCMI_IRQHandler(void);

#define WRAP_IRQ(name) static void name##_isr(const void *arg) { ARG_UNUSED(arg); name(); }
WRAP_IRQ(USART3_IRQHandler)
WRAP_IRQ(TIM2_IRQHandler)
WRAP_IRQ(DMA2_Stream0_IRQHandler)
WRAP_IRQ(DCMI_IRQHandler)

#ifdef ETHERNET_CRYPTO
#include "bridge.h"
K_SEM_DEFINE(work_ready, 0, 8);
void ec_notify(void) { k_sem_give(&work_ready); }
void ec_trace_poll(void);
#endif
K_SEM_DEFINE(network_ready, 0, 1);
K_SEM_DEFINE(sent_signal, 0, 80);
K_THREAD_STACK_DEFINE(net_stack, 6144);
K_THREAD_STACK_DEFINE(uart_stack, 4096);
static struct k_thread net_thread, uart_thread;

#ifdef CONFIG_TRACING_USER
#include "hooks.h"
static k_tid_t radio_tid;
static unsigned id_of(k_tid_t t)
{
    return t == radio_tid ? 'r' : t == &net_thread ? 'l' : t == &uart_thread ? 'c' : 'i';
}
void sys_trace_thread_switched_in_user(void)
{
    sv_in(id_of(k_current_get()));
}
void sys_trace_thread_sched_ready_user(k_tid_t t)
{
    sv_ready(id_of(t));
}
void sys_trace_k_thread_sleep_ticks_enter_user(k_timeout_t timeout)
{
    ARG_UNUSED(timeout);
    sv_sleep(id_of(k_current_get()));
}
#endif

static void network(void *a, void *b, void *c)
{
    bench_network_init();
    k_sem_give(&network_ready);
    for (;;) {
#if defined(ETHERNET_CRYPTO) && defined(CONFIG_TRACING_USER)
        ec_trace_poll();
#endif
        bench_network_step();
        k_sleep(K_TICKS(1));
    }
}

static void uart(void *a, void *b, void *c)
{
    for (;;) {
        bench_uart_step();
        if (!k_sem_take(&sent_signal, K_NO_WAIT))
            app_cli_radio_message();
        k_msleep(1);
    }
}

int main(void)
{
    IRQ_CONNECT(39, 5, USART3_IRQHandler_isr, NULL, 0);
    IRQ_CONNECT(28, 5, TIM2_IRQHandler_isr, NULL, 0);
    IRQ_CONNECT(56, 5, DMA2_Stream0_IRQHandler_isr, NULL, 0);
    IRQ_CONNECT(78, 5, DCMI_IRQHandler_isr, NULL, 0);
    bench_board_init();
#ifdef ETHERNET_CRYPTO
    if (!bridge_init_checked()) return -1;
#endif
    k_thread_create(&net_thread, net_stack, K_THREAD_STACK_SIZEOF(net_stack),
                    network, NULL, NULL, NULL, 1, 0, K_NO_WAIT);
    k_thread_create(&uart_thread, uart_stack, K_THREAD_STACK_SIZEOF(uart_stack),
                    uart, NULL, NULL, NULL, 1, 0, K_NO_WAIT);
    k_msleep(110);
    if (!radio_board_init() || !radio_init())
        return -1;
    k_sem_take(&network_ready, K_FOREVER);
#ifdef CONFIG_TRACING_USER
    radio_tid = k_current_get();
#endif
#ifdef ETHERNET_CRYPTO
    ec_radio_ready();
    for (;;) {
#ifdef CONFIG_TRACING_USER
        if (!k_sem_count_get(&work_ready)) sv_sleep('r');
#endif
        if (!k_sem_take(&work_ready,K_FOREVER)) ec_consume();
    }
#else
    latency_start();
    for (;;) {
        if (latency_poll()) {
            static const uint8_t packet[] = "helloy world";
            bool ok = radio_transmit(packet, sizeof(packet) - 1);
            latency_finish(ok);
            if (ok)
                k_sem_give(&sent_signal);
        }
        k_sleep(K_TICKS(1));
    }
#endif
}

/* CLI and network services can both access flash. */
K_MUTEX_DEFINE(flash_mutex);
bool flash_access_init(void) { return true; }
bool flash_access_take(void) { return k_mutex_lock(&flash_mutex, K_MSEC(100)) == 0; }
void flash_access_give(void) { k_mutex_unlock(&flash_mutex); }
