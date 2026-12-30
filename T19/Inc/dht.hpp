#ifndef T19_DHT_HPP
#define T19_DHT_HPP

#include <cstdint>

/* DHT22 = AM2302: temperature and humidity of the air, one data wire on D4 (PB5) with
   10 k to 3V3. */
namespace dht {

inline constexpr int16_t kNone = INT16_MIN;

struct Air {
	int16_t c10  = kNone;    /* 0.1 C */
	int16_t rh10 = kNone;    /* 0.1 % */
};

/* fall: times of the falling edges in us, a 16-bit counter. One bit = 50 us low, then high
   for 27 us (0) or 70 us (1), so 77 or 120 us from edge to edge. The last 41 edges are the
   40 bits; edges before them are the start of the answer. kNone if anything is wrong. */
inline Air decode(const uint16_t *fall, uint32_t n)
{
	if (n < 41u) {
		return {};
	}
	fall += n - 41u;
	uint8_t b[5] = {};
	for (uint32_t i = 0; i < 40u; i++) {
		const uint16_t d = static_cast<uint16_t>(fall[i + 1u] - fall[i]);
		if (d < 60u || d > 160u) {
			return {};
		}
		b[i / 8u] = static_cast<uint8_t>(b[i / 8u] << 1 | (d > 98u ? 1u : 0u));
	}
	const int32_t rh = b[0] << 8 | b[1];
	const int32_t t = (b[2] & 0x7F) << 8 | b[3];             /* bit 15 is the sign */
	if (static_cast<uint8_t>(b[0] + b[1] + b[2] + b[3]) != b[4] || rh > 1000 || t > 800) {
		return {};
	}
	return {static_cast<int16_t>((b[2] & 0x80) != 0 ? -t : t), static_cast<int16_t>(rh)};
}

/* 12 ms. The sensor answers with the values of the call before, and measures again after
   it: at one call a minute the values are one minute old. */
Air read();

}

#endif
