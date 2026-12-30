#ifndef T19_ACQ_HPP
#define T19_ACQ_HPP

#include "t19_cfg.hpp"

/* Two ADCs, one input each, both started by the same TIM6 edge with the same
   clock and the same sampling time. So the two samples are simultaneous.

     E  ADC2 IN15 = PB0 = A3   OPAMP2 output (input PA6 = D12)
     B  ADC1 IN5  = PA0 = A0   clamp B on 22 Ohm

   Each sample is the sum of 16 conversions, taken over 84 us. */
namespace acq {

void init();                         /* after pga::init(); TIM6 stopped */

struct Block {
	const uint16_t *ch[t19::kNch];
	uint32_t index;                  /* blocks since boot, the lost ones included */
};

/* True when a block is ready. It stays valid until release(). */
bool take(Block &b);
void release();

uint32_t missed();                   /* blocks lost because main was busy */
uint32_t errors();                   /* overruns, or an ADC that was late */

float vdda();                        /* V, from VREFINT, last second */
float temp_c();                      /* the internal sensor, +-5 degC absolute; good for changes */

}

#endif
