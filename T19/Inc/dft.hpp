#ifndef T19_DFT_HPP
#define T19_DFT_HPP

#include <cstdint>

/* One block of samples, one bin, Hann window. No HAL: also builds on the host
   (T19/test/dft_test.cpp).

   The mains is not exactly at the bin. That turns the phase of every channel by
   the same angle, so the phase DIFFERENCES do not see it. The amplitude reads
   0.2 % low at 0.05 Hz off. */
namespace dft {

struct Ch {
	double   mean;     /* raw units */
	double   rms;      /* raw units, DC removed, everything */
	double   a1;       /* raw units, rms of the bin */
	double   ph;       /* rad, for a1 * sin(w t + ph), t = 0 at the first sample */
	double   rest;     /* raw units, rms without DC and without the bin */
	uint16_t vmin;
	uint16_t vmax;
};

/* n = whole number of periods of spp samples. */
void analyze(const uint16_t *const *ch, uint32_t nch, uint32_t n, uint32_t spp, Ch *out);

/* a - b in -pi .. +pi */
double wrap(double rad);

}

#endif
