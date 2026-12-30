#ifndef T19_UTC_HPP
#define T19_UTC_HPP

#include <cstdint>

/* The RTC, on the 32.768 kHz crystal, in UTC. It goes on through a reset, not
   through a power loss: VBAT is on VDD (SB45). Then now() is 0 until the time is
   set again. With SB45 open and a coin cell on VBAT (CN7 pin 33) it goes on. */
namespace utc {

void init();                       /* after SystemClock_Config(), which starts the crystal */
bool set(uint32_t unix_s);         /* false: no crystal, or not in 2026 - 2099 */
uint32_t now();                    /* seconds since 1970; 0 = the time was never set */

}

#endif
