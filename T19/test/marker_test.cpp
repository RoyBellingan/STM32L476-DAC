/* The contact logic of the test marker, with a bad contact.

     g++ -std=c++23 -O2 -Wall -Wextra -IT19/Inc T19/test/marker_test.cpp -o build/marker_test && build/marker_test */
#include "marker.hpp"

#include <cstdio>

int main()
{
	int bad = 0;
	const auto want = [&bad](const char *what, uint32_t got, uint32_t exp) {
		std::printf("%s %-46s %lu, want %lu\n", got == exp ? "ok  " : "FAIL", what,
		            static_cast<unsigned long>(got), static_cast<unsigned long>(exp));
		bad += got != exp;
	};
	/* Start close to the wrap of the ms counter: it wraps during the test. */
	uint32_t t = 0xFFFF'F000u;
	t19::Marker m(t);
	uint32_t n = 0;
	const auto run = [&](bool low, uint32_t ms) {
		for (uint32_t i = 0; i < ms; i++) {
			n += m.poll(low, ++t);
		}
	};
	run(true, 3000);
	want("shorted at power on: no new test", n, 0);
	want("  but it is changing", m.changing(), 1);
	run(false, 2100);
	want("open for 2 s: ready", m.changing(), 0);
	run(true, 20);
	run(false, 500);
	want("a touch of 20 ms is ignored", n, 0);
	want("  and is not a change", m.changing(), 0);
	run(true, 3000);
	want("a short of 3 s: one new test", n, 1);
	run(false, 1900);
	want("1.9 s after it: still changing", m.changing(), 1);
	run(false, 200);
	want("2.1 s after it: ready", m.changing(), 0);
	for (int i = 0; i < 30; i++) {
		run(true, 70);
		run(false, 130);
	}
	want("a bad contact for 6 s: one new test", n, 2);
	run(false, 2100);
	want("  then ready", m.changing(), 0);
	run(true, 200);
	run(false, 2100);
	want("a short press of the button: one new test", n, 3);
	std::puts(bad != 0 ? "FAILED" : "all ok");
	return bad != 0 ? 1 : 0;
}
