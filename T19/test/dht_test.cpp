/* decode() of the DHT22 on pulses made of code.

     g++ -std=c++23 -O2 -Wall -Wextra -IT19/Inc T19/test/dht_test.cpp -o build/dht_test && build/dht_test */
#include "dht.hpp"

#include <cstdio>
#include <vector>

namespace {

int g_bad;

void check(bool ok, const char *what)
{
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	g_bad += ok ? 0 : 1;
}

/* the falling edges of an answer that starts at t0; skew = how wrong the clocks are */
std::vector<uint16_t> pulses(const uint8_t (&b)[5], double t0, double skew, uint32_t extra)
{
	std::vector<uint16_t> v;
	for (uint32_t i = 0; i < extra; i++) {
		v.push_back(static_cast<uint16_t>(t0 - 30.0));       /* a glitch when the line is let go */
	}
	double t = t0;
	v.push_back(static_cast<uint16_t>(static_cast<uint32_t>(t)));
	t += 160.0 * skew;
	v.push_back(static_cast<uint16_t>(static_cast<uint32_t>(t)));
	for (uint32_t i = 0; i < 40u; i++) {
		t += ((b[i / 8u] >> (7u - i % 8u) & 1) != 0 ? 120.0 : 77.0) * skew;
		v.push_back(static_cast<uint16_t>(static_cast<uint32_t>(t)));
	}
	return v;
}

bool is(const std::vector<uint16_t> &v, int c10, int rh10)
{
	const dht::Air a = dht::decode(v.data(), static_cast<uint32_t>(v.size()));
	return a.c10 == c10 && a.rh10 == rh10;
}

}

int main()
{
	/* the two examples of the AM2302 data sheet: 65.2 %, 35.1 C and -10.1 C */
	const uint8_t warm[5] = {0x02, 0x8C, 0x01, 0x5F, 0xEE}, cold[5] = {0x02, 0x8C, 0x80, 0x65, 0x73};
	const int none = dht::kNone;
	check(is(pulses(warm, 2030, 1.0, 0), 351, 652), "35.1 C, 65.2 %");
	check(is(pulses(cold, 2030, 1.0, 0), -101, 652), "-10.1 C");
	check(is(pulses(warm, 64000, 1.0, 0), 351, 652), "the counter goes over 65535");
	check(is(pulses(warm, 2030, 0.85, 1), 351, 652) && is(pulses(warm, 2030, 1.2, 2), 351, 652),
	      "15 % fast, 20 % slow, glitches before the answer");
	std::vector<uint16_t> v = pulses(warm, 2030, 1.0, 0);
	v.erase(v.begin() + 20);
	check(is(v, none, none), "an edge is missing");
	check(is({}, none, none) && is({5, 6}, none, none), "no sensor");
	uint32_t wrong = 0;
	for (uint32_t i = 0; i < 40u; i++) {
		uint8_t b[5] = {0x02, 0x8C, 0x01, 0x5F, 0xEE};
		b[i / 8u] ^= static_cast<uint8_t>(0x80u >> i % 8u);
		wrong += is(pulses(b, 2030, 1.0, 0), none, none) ? 0u : 1u;
	}
	check(wrong == 0u, "each of the 40 bits wrong once");
	const uint8_t high[5] = {0x03, 0xE9, 0x00, 0x00, 0xEC};
	check(is(pulses(high, 2030, 1.0, 0), none, none), "100.1 % is not possible");
	return g_bad == 0 ? 0 : 1;
}
