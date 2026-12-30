#ifndef T19_TEXT_HPP
#define T19_TEXT_HPP

#include "rec.hpp"

#include <cstddef>

/* A row as text: the same on the serial port and on the card. tools/t19.py reads
   it (COLS): change both together. No HAL. */
namespace t19 {

inline constexpr const char *kHeader =
	"#kind,boot,mark,t_s,flags,temp_c,vdda_mv,missed,f_hz,e_mv,b_mv,e_rest_mv,b_rest_mv,"
	"eb_deg,e_dc_mv,e_pk_mv,utc,air_c,rh\r\n";

inline constexpr uint32_t kRowMax = 240;

void row_text(char *s, size_t n, char kind, const Rec &r);

/* The file of a row: 20261230.CSV, one per UTC day. Without a time: B0006.CSV, by the
   number of the start. 8.3 names: FatFs is built without long names. */
void file_name(char *s, size_t n, const Rec &r);

}

#endif
