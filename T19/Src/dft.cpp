#include "dft.hpp"

#include <cmath>
#include <numbers>

namespace dft {

double wrap(double rad)
{
	return std::remainder(rad, 2.0 * std::numbers::pi);
}

void analyze(const uint16_t *const *ch, uint32_t nch, uint32_t n, uint32_t spp, Ch *out)
{
	constexpr float kTwoPi = 2.0f * std::numbers::pi_v<float>;

	for (uint32_t c = 0; c < nch; c++) {
		const uint16_t *src = ch[c];
		uint64_t sum = 0;
		uint16_t lo = 0xFFFFu;
		uint16_t hi = 0;
		for (uint32_t i = 0; i < n; i++) {
			const uint16_t v = src[i];
			sum += v;
			lo = (v < lo) ? v : lo;
			hi = (v > hi) ? v : hi;
		}
		const double mean = static_cast<double>(sum) / n;
		const int32_t m = static_cast<int32_t>(mean + 0.5);

		uint64_t sq = 0;       /* of v - m: at most 5000 x 2^32, fits */
		double x = 0.0;
		double y = 0.0;
		for (uint32_t k = 0; k < spp; k++) {
			/* All the samples with the same sine value: one product in double per
			   k, so the software double stays cheap on the Cortex-M4. */
			float acc = 0.0f;
			for (uint32_t i = k; i < n; i += spp) {
				const int32_t v = static_cast<int32_t>(src[i]) - m;
				sq += static_cast<uint64_t>(static_cast<int64_t>(v) * v);
				const float w = 0.5f - 0.5f * std::cos(kTwoPi * static_cast<float>(i) / static_cast<float>(n));
				acc += w * static_cast<float>(v);
			}
			const double a = 2.0 * std::numbers::pi * k / spp;
			x += static_cast<double>(acc) * std::sin(a);
			y += static_cast<double>(acc) * std::cos(a);
		}
		/* Sum of the window = n / 2, so the peak is 2 |S| / (n / 2). */
		const double pk = 4.0 * std::sqrt(x * x + y * y) / n;
		const double d = mean - m;
		const double ms = static_cast<double>(sq) / n - d * d;

		Ch &r = out[c];
		r.mean = mean;
		r.rms = std::sqrt(ms > 0.0 ? ms : 0.0);
		r.a1 = pk / std::numbers::sqrt2;
		r.ph = std::atan2(y, x);
		const double rest = ms - r.a1 * r.a1;
		r.rest = std::sqrt(rest > 0.0 ? rest : 0.0);
		r.vmin = lo;
		r.vmax = hi;
	}
}

}
