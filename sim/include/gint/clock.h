/* Host stand-in for gint/clock.h: use the SDK's clock instead. */
#ifndef GINT_CLOCK
#define GINT_CLOCK
#include <stdint.h>
void sleep_us(uint64_t us) __attribute__((error("Use cg_sleep_ms() from cg.h, not gint's sleep_us()/sleep_ms().")));
#define sleep_ms(ms) sleep_us((ms) * 1000ull)
#endif
