// test stub (gb_host.c): the watchdog, which gb_host.c watches
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { uint32_t ctrl; } host_watchdog_t;
extern host_watchdog_t *watchdog_hw;
#define WATCHDOG_CTRL_ENABLE_BITS 1u
void watchdog_update(void);
void watchdog_enable(uint32_t ms, bool pause_on_debug);
