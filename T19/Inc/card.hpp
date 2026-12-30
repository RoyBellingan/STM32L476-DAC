#ifndef T19_CARD_HPP
#define T19_CARD_HPP

#include "rec.hpp"

/* Rows as text on the SD card (FAT32), see text.hpp. No HAL: also builds on the
   host (T19/test/card_test.cpp). */
namespace card {

bool mount();
bool ok();                                          /* the last access was good */
/* Opens, adds and closes, so a power loss costs only what is not written yet. After an
   error, the next call starts the card again. */
bool write(const t19::Rec *rows, uint32_t n);
/* Adds a header and its data to the .BIN file with the name of row r. */
bool blob(const t19::Rec &r, const void *head, uint32_t nh, const void *data, uint32_t nd);
uint32_t error();                                   /* FRESULT of the last error, 0 = none */

}

#endif
