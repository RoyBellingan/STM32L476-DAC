#ifndef T19_REC_HPP
#define T19_REC_HPP

#include <cstddef>
#include <cstdint>

/* One row per second, 64 bytes, as it is in flash. No HAL. tools/t19.py reads
   the same layout from a flash dump: change both together. */
namespace t19 {

inline constexpr uint32_t kMagic  = 0x63393154u;   /* "T19c" */
/* Older rows, still in flash after an update: "T19a" had another value in place of utc; "T19a"
   and "T19b" had two floats of a third input in place of spare, air_c10 and rh10. */
inline constexpr uint32_t kMagicA = 0x61393154u;
inline constexpr uint32_t kMagicB = 0x62393154u;
inline constexpr int16_t  kNone   = INT16_MIN;     /* no value, in air_c10 and rh10 */

enum Flag : uint16_t {
	kFlagEClip  = 1u << 0,   /* PGA output near a rail */
	kFlagELow   = 1u << 1,
	kFlagNoB    = 1u << 2,
	/* 1 << 3 and 1 << 7: a third input, in older rows */
	kFlagNew    = 1u << 4,   /* the test number changed during this block or the one before */
	kFlagTest   = 1u << 5,   /* the DAC test signal was on */
	kFlagBClip  = 1u << 6,
	kFlagAdcErr = 1u << 8,
	kFlagNoLse  = 1u << 9,   /* the clock is not on the crystal: f_hz is wrong */
	kFlagChange = 1u << 10,  /* D7 was on GND, or the button pressed, up to 2 s before: hands on the clamps */
	kFlagCard   = 1u << 11,  /* the card was written during this block: it takes current from the supply */
	kFlagNoCard = 1u << 12,  /* the card does not work: the rows go to flash */
};

struct Rec {
	uint32_t magic;
	uint16_t boot;           /* 1, 2, ... one number per start */
	uint16_t mark;           /* test number: 0 in an empty log, +1 per short of D7 or press */
	uint32_t t_s;            /* block number since the start */
	uint16_t flags;
	int16_t  temp_c10;
	uint16_t vdda_mv;
	uint16_t missed;
	float    f_hz;           /* mains, from B; NaN if none */
	float    e_mv;           /* rms at D12 */
	float    b_mv;           /* rms at A0 */
	uint32_t spare;          /* 0 */
	float    e_rest_mv;      /* rms of all the rest, at D12 */
	float    b_rest_mv;
	float    eb;             /* rad, phase E - B; NaN if one is missing */
	int16_t  air_c10;        /* DHT22: 0.1 C, 0.1 %; kNone without the sensor */
	int16_t  rh10;
	uint32_t utc;            /* s since 1970 at the end of the block; 0 = the clock is not set */
	uint16_t e_dc_mv;        /* PGA output, should be about VDDA / 2 */
	uint16_t e_pk_mv;        /* PGA output, larger of max - mean, mean - min */
	uint32_t crc;            /* CRC-32 (zlib) of the 60 bytes before */
};
static_assert(sizeof(Rec) == 64);
static_assert(offsetof(Rec, crc) == 60);

uint32_t crc32(const void *data, uint32_t len);

}

#endif
