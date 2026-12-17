#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
bool radio_board_init(void);
bool radio_init(void);
#ifdef ETHERNET_CRYPTO
void radio_off(void);
#endif
bool radio_transmit(const uint8_t *data, uint8_t length);
void radio_task(void *argument);
#ifdef __cplusplus
}
#endif
