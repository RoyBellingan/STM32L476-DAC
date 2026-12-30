/* Host test for T19/Src/dft.cpp.

     g++ -std=c++23 -O2 -Wall -Wextra -IT19/Inc T19/test/dft_test.cpp T19/Src/dft.cpp \
         -o build/dft_test && build/dft_test

   Two channels like the board: E small on 1.66 V, B 87 counts. */
#include "dft.hpp"
#include "t19_cfg.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <random>
#include <vector>

namespace {

int g_fail = 0;

void near(const char *what, double got, double want, double tol)
{
	const bool ok = std::fabs(got - want) <= tol;
	std::printf("%s %-34s got %.6f want %.6f tol %.1e\n", ok ? "ok  " : "FAIL", what, got, want, tol);
	g_fail += ok ? 0 : 1;
}

uint16_t code(double v)
{
	return static_cast<uint16_t>(std::clamp(std::lround(v), 0L, 65520L));
}

}

int main()
{
	using namespace t19;
	constexpr double kPi = std::numbers::pi;
	std::mt19937 rng(1);
	std::normal_distribution<double> nd(0.0, 1.0);

	for (double f : {49.9493, 49.9993, 50.0493, 50.1493}) {
		for (double th : {1.34, -1.8, 3.1}) {
			std::vector<uint16_t> v[kNch];
			const double p0 = 0.7;      /* phase of the mains voltage at t = 0 */
			for (uint32_t i = 0; i < kBlock; i++) {
				const double w = 2 * kPi * f * i / kFsHz + p0;
				/* E: 200 mV rms at the ADC, 5 % 3rd, noise. B: 70 mV rms + noise. */
				v[kE].push_back(code(33000 + 5600 * std::sin(w + th) + 280 * std::sin(3 * w) + 300 * nd(rng)));
				v[kB].push_back(code(32760 + 1960 * std::sin(w + 0.02) + 50 * nd(rng)));
			}
			const uint16_t *p[kNch] = {v[0].data(), v[1].data()};
			dft::Ch r[kNch];
			dft::analyze(p, kNch, kBlock, kSpp, r);
			std::printf("f = %.4f Hz, theta = %.2f\n", f, th);
			near("E - B (rad)", dft::wrap(r[kE].ph - r[kB].ph - th + 0.02), 0.0, 3e-3);
			near("E amplitude (rms)", r[kE].a1 / (5600 / std::numbers::sqrt2), 1.0, 0.02);
			near("B amplitude (rms)", r[kB].a1 / (1960 / std::numbers::sqrt2), 1.0, 0.02);
			near("E mean", r[kE].mean, 33000, 30);
			if (std::fabs(f - kBinHz) < 1e-3) {
				/* A small difference of large numbers: a1 has 5 units of noise, and that is
				   57 units (1 sigma) here. `rest` is only a rough check. */
				near("E rest (rms)", r[kE].rest, std::hypot(300, 280 / std::numbers::sqrt2), 170);
			}
		}
	}
	std::printf("%s\n", g_fail ? "FAILED" : "all ok");
	return g_fail ? 1 : 0;
}
