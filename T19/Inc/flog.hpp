#ifndef T19_FLOG_HPP
#define T19_FLOG_HPP

#include "rec.hpp"

/* The spare log: flash bank 2, 512 KB, 8192 rows. With the card one row a minute, 5.7
   days; without it every row, 2 h 16 min. It survives a reset, a flat battery and a new firmware. The program runs from bank 1, so writing to
   bank 2 does not stop it. */
namespace flog {

inline constexpr uint32_t kBase = 0x0808'0000u;
inline constexpr uint32_t kRows = 512u * 1024u / sizeof(t19::Rec);

void init();                       /* finds the end of the log and the next boot number */
bool usable();                     /* false: not a 1 MB part, or the banks are swapped */
void seal(t19::Rec &r);            /* fills magic, boot, crc */
bool append(const t19::Rec &r);    /* a sealed row; false when full or on an error */
bool erase();                      /* the whole of bank 2, about 25 ms */
uint32_t used();
uint16_t boot();
const t19::Rec *row(uint32_t i);   /* nullptr if the row is not valid */

}

#endif
