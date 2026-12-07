#pragma once
#include <stdint.h>
#include <stdbool.h>

enum { samples_per_mode = 40 };
struct latency_sample {
    uint32_t event, observed, spi_start, sent;
};
bool bench_network_ready(void);
void latency_start(void);
bool latency_poll(void);
void latency_spi_start(void);
void latency_finish(bool sent);
void latency_load(void);
