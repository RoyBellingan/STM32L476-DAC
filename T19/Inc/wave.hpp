#ifndef T19_WAVE_HPP
#define T19_WAVE_HPP

#include "acq.hpp"
#include "rec.hpp"

/* The waveform itself: 2 s of E and B, every sample (5000 per second), once per
   test. For the harmonics, and to compare two tests sample by sample. It needs no
   PC, so it also works on the cell.

   Place: flash bank 1, upper half, 6 slots. The program must stay below 256 KB.
   Both blocks go to RAM first and to flash after, so that no flash write runs
   while they are sampled. tools/t19.py waves reads the same layout.

   With a card, one block (1 s) also goes there every minute: the same header and
   samples, one after the other in 20261230.BIN (main.cpp, store()). */
namespace wave {

inline constexpr uint32_t kBase      = 0x0804'0000u;
inline constexpr uint32_t kPage      = 2048u;
inline constexpr uint32_t kSlotPages = 21u;
inline constexpr uint32_t kSlots     = 6u;
inline constexpr uint32_t kBlocks    = 2u;
inline constexpr uint32_t kSettle    = 3u;      /* blocks between the last hand and the first sample */
inline constexpr uint32_t kMagic     = 0x77393154u;      /* "T19w" */

struct Hdr {
	uint32_t magic;
	uint16_t boot;
	uint16_t mark;
	uint32_t t_s;            /* block number of the first sample / kBlock */
	uint32_t n;              /* samples per channel; E first, then B */
	float    fs_hz;
	uint16_t vdda_mv;
	uint16_t gain;           /* of E. mV at the pin = raw * vdda_mv / (4095 * 16) / gain */
	uint32_t data_crc;
	uint32_t crc;            /* of the 28 bytes before */
};
static_assert(sizeof(Hdr) == 32);
static_assert(offsetof(Hdr, crc) == 28);
static_assert(sizeof(Hdr) + 4u * kBlocks * t19::kBlock <= kSlotPages * kPage);

/* The header of n samples that start with block b. Both CRCs are still missing. */
Hdr head(const acq::Block &b, const t19::Rec &r, uint32_t n);

void init();
void arm();                          /* one waveform, kSettle blocks from now */
/* Call for every block, after the row is written. hands: D7 was closed, start
   again. True when a waveform was just saved. */
bool on_block(const acq::Block &b, const t19::Rec &r, bool hands);
bool erase();                        /* up to 3 s; samples are lost meanwhile */
uint32_t used();

}

#endif
