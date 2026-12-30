#ifndef T19_SD_HPP
#define T19_SD_HPP

#include <cstdint>

/* An SD card on SPI3, one block at a time, with the checksums on: PC10 = CLK,
   PC11 = DO, PC12 = DI, PD2 = CS (CN7 pins 1 - 4). Only FatFs calls it. */
namespace sd {

enum class Step : uint8_t {
	kNone,          /* no error */
	kSilent,        /* no answer to CMD0: no card, no supply, or a wire */
	kVoltage,       /* CMD8: does not take 3.3 V, or a bad wire */
	kStart,         /* ACMD41: does not become ready in 1 s */
	kSetup,         /* CMD58 or CMD16 */
	kRead,
	kWrite,
};

bool init();
bool ready();
void forget();                     /* the next access starts the card again */
bool read(uint32_t block, uint8_t *dst);
bool write(uint32_t block, const uint8_t *src);
Step last_error();

}

#endif
