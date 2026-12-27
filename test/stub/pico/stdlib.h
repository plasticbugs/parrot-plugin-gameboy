// test stub (gb_host.c): what gb.c takes from the Pico SDK, on the Mac
#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef unsigned int uint;
uint32_t time_us_32(void);          // gb_host.c's clock: the cart's time, made up
static inline void tight_loop_contents(void) {}
#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
