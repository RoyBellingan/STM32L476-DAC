#ifndef T19_SD_PORT_HPP
#define T19_SD_PORT_HPP

#include <cstdint>

/* The wires and the time for sd.cpp. On the board: sd_port.cpp. On the host: a card
   made of code (T19/test/card_test.cpp). */
namespace sd::port {

void init();                       /* pins, CS high, 312 kHz */
void fast();                       /* 2.5 MHz */
void cs(bool high);
uint8_t xchg(uint8_t v);
uint32_t ms();
void wait(uint32_t ms);

}

#endif
