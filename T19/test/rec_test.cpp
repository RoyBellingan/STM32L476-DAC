/* Writes a synthetic flash image for tools/t19.py: 3 tests, 60 s each, one bad row, and a
   reset in the middle of test 1.

     g++ -std=c++23 -O2 -Wall -Wextra -IT19/Inc T19/test/rec_test.cpp T19/Src/rec.cpp \
         -o build/rec_test && build/rec_test build/t19_flash.bin
     python3 tools/t19.py report build/t19_flash.bin --places a,b,a2

   Expected: E - B = 79.0, 83.0 (twice, boot 1 and 2), 79.5 deg; b against
   a = +70 mrad. No row with the hand (90 deg and more): sd and drift are 0. */
#include "rec.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

int main(int argc, char **argv)
{
	using namespace t19;
	const char kCheck[] = "123456789";
	if (crc32(kCheck, 9) != 0xCBF43926u) {
		std::puts("FAIL crc32");
		return 1;
	}
	std::vector<unsigned char> img(512 * 1024, 0xFF);
	const float deg = 3.14159265f / 180.0f;
	uint32_t n = 0;
	for (uint16_t m = 0; m < 3; m++) {
		for (uint32_t i = 0; i < 60; i++, n++) {
			Rec r = {};
			r.magic = kMagic;
			const bool second = m == 2 || (m == 1 && i >= 40);
			r.boot = second ? 2 : 1;
			r.mark = m;
			r.t_s = second ? n - 100 : n;
			/* D7 on GND for 5 rows */
			r.flags = static_cast<uint16_t>(((i < 2 && m > 0) ? kFlagNew : 0) | ((i < 5 && m > 0) ? kFlagChange : 0));
			r.temp_c10 = 231;
			r.vdda_mv = 3301;
			r.f_hz = 49.98f;
			const float th = (m == 0) ? 80.0f : (m == 1) ? 84.0f : 80.5f;
			r.e_mv = (m == 1) ? 12.0f : 20.0f;
			r.b_mv = 70.0f;
			r.air_c10 = -15;
			r.rh10 = 655;
			/* wrong during the short and 4 s after it: the hand is still there */
			const float hand = (i < 9 && m > 0) ? 10.0f : 0.0f;
			r.eb = (th + hand - 1.0f) * deg;
			r.utc = 1798646400u + n;           /* 2026-12-30 16:00:00 */
			r.e_dc_mv = 1655;
			r.e_pk_mv = 240;
			r.crc = crc32(&r, offsetof(Rec, crc));
			if (n == 30) {
				r.crc ^= 1u;
			}
			std::memcpy(&img[n * sizeof(Rec)], &r, sizeof(r));
		}
	}
	std::FILE *f = std::fopen(argc > 1 ? argv[1] : "t19_flash.bin", "wb");
	if (f == nullptr) {
		return 1;
	}
	std::fwrite(img.data(), 1, img.size(), f);
	std::fclose(f);
	std::puts("ok");
	return 0;
}
