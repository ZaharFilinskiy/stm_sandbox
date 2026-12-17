#pragma once
#include <stdint.h>
#include <stdbool.h>
struct netif;
struct pbuf;
#ifndef MB_PORT
#define MB_PORT 502
#endif
struct counts {
    uint32_t adu,selected,large,vlan,fragment,invalid,overflow,peak;
    uint32_t no_key,aead_error,ok,failed,packets,timeouts,bad_mbap,connections;
    uint32_t done,armed,listener,clock_hz,maccr,cache_on,rf_config,rf_channel;
    uint32_t rf_autoack,rf_dynamic,rf_feature,rf_setup,rf_width,rf_aw;
};
extern volatile struct counts ec_stats;
bool bridge_init_checked(void);
void bridge_rx(struct netif *net,struct pbuf *p);
bool modbus_start(void);
#ifdef EC_LOOP
void ec_consume(void);
void ec_radio_ready(void);
#endif
