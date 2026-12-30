#include "rec.hpp"

namespace t19 {

uint32_t crc32(const void *data, uint32_t len)
{
	const uint8_t *p = static_cast<const uint8_t *>(data);
	uint32_t c = 0xFFFFFFFFu;
	for (uint32_t i = 0; i < len; i++) {
		c ^= p[i];
		for (uint32_t k = 0; k < 8u; k++) {
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
		}
	}
	return ~c;
}

}
