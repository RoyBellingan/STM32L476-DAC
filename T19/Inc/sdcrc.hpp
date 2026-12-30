#ifndef T19_SDCRC_HPP
#define T19_SDCRC_HPP

#include <cstdint>

/* The two checksums of an SD card. No HAL. */
namespace sd {

/* CRC-7 of a command, with the stop bit: the last byte of the frame. */
constexpr uint8_t crc7(const uint8_t *p, uint32_t n)
{
	uint32_t c = 0;
	for (uint32_t i = 0; i < n; i++) {
		c ^= p[i];
		for (uint32_t k = 0; k < 8u; k++) {
			c = (c & 0x80u) != 0u ? (c << 1) ^ 0x12u : c << 1;
		}
		c &= 0xFFu;
	}
	return static_cast<uint8_t>(c | 1u);
}

/* CRC-16 of a data block (polynomial 0x1021, start 0). */
constexpr uint16_t crc16(uint16_t crc, uint8_t v)
{
	uint32_t c = static_cast<uint32_t>(crc >> 8 | crc << 8) & 0xFFFFu;
	c ^= v;
	c ^= (c & 0xFFu) >> 4;
	c ^= c << 12 & 0xFFFFu;
	c ^= (c & 0xFFu) << 5;
	return static_cast<uint16_t>(c);
}

}

#endif
