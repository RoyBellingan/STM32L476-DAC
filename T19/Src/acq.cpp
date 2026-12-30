#include "acq.hpp"

#include "main.h"

#include <atomic>

namespace acq {
namespace {

using namespace t19;

/* ADC clock = HCLK / 4 = 19.99 MHz, synchronous, so the delay from TIM6 to the
   sampling is fixed. Sample 92.5 + 12.5 cycles, 16 times: 84 us of the 200 us.
   The PGA output settles slowly on the ADC. Measured 2026-12-28, E against the
   same signal on A0: gain 7.74 at 24.5 cycles, 7.79 at 47.5, 7.96 at 92.5. */
constexpr uint32_t kSmpSig = 5u;     /* 92.5 cycles, 4.6 us */
constexpr uint32_t kSmp247 = 6u;     /* 247.5 cycles, 12.4 us: VREFINT needs 4, the sensor 5 */
constexpr uint32_t kChB = 5u;
constexpr uint32_t kChE = 15u;
constexpr uint32_t kChVref = 0u;
constexpr uint32_t kChTemp = 17u;
constexpr uint32_t kInjEvery = 40u;  /* one VREFINT + sensor pair every 8 ms. Not 10: that is in
                                        step with 50 and 100 Hz ripple on the supply */

/* DS10198: factory values at VDDA = 3.0 V, 12 bits. */
const volatile uint16_t *const kVrefCal = reinterpret_cast<const volatile uint16_t *>(0x1FFF75AAu);
const volatile uint16_t *const kTs30    = reinterpret_cast<const volatile uint16_t *>(0x1FFF75A8u);
const volatile uint16_t *const kTs110   = reinterpret_cast<const volatile uint16_t *>(0x1FFF75CAu);

uint16_t g_buf[2][kNch][kBlock];
uint32_t g_w;                        /* the buffer the ISR fills */
uint32_t g_i;
uint32_t g_index;
std::atomic<int32_t>  g_ready{-1};
uint32_t g_ready_index;
std::atomic<uint32_t> g_missed{0};
std::atomic<uint32_t> g_errors{0};

uint32_t g_vr_acc;
uint32_t g_ts_acc;
uint32_t g_inj_n;
std::atomic<uint32_t> g_vr_mean{0};  /* x 16 */
std::atomic<uint32_t> g_ts_mean{0};

/* CR bits that hardware clears: never write them back as 1. */
constexpr uint32_t kCrRs = ADC_CR_ADCAL | ADC_CR_JADSTP | ADC_CR_ADSTP | ADC_CR_JADSTART
                         | ADC_CR_ADSTART | ADC_CR_ADDIS | ADC_CR_ADEN;

void cr_write(ADC_TypeDef *a, uint32_t clear, uint32_t set)
{
	a->CR = (a->CR & ~(kCrRs | clear)) | set;
}

void setup(ADC_TypeDef *a, uint32_t channel)
{
	cr_write(a, ADC_CR_DEEPPWD, 0);
	cr_write(a, 0, ADC_CR_ADVREGEN);
	HAL_Delay(1);                    /* regulator 20 us */
	a->DIFSEL = 0;
	cr_write(a, ADC_CR_ADCALDIF, ADC_CR_ADCAL);
	while ((a->CR & ADC_CR_ADCAL) != 0u) {
	}
	for (uint32_t i = 0; i < 200u; i++) {   /* 4 ADC clocks before ADEN */
		__NOP();
	}
	a->ISR = ADC_ISR_ADRDY;
	cr_write(a, 0, ADC_CR_ADEN);
	while ((a->ISR & ADC_ISR_ADRDY) == 0u) {
	}
	a->SMPR1 = (channel < 10u) ? (kSmpSig << (3u * channel)) : 0u;
	a->SMPR2 = (channel < 10u) ? 0u : (kSmpSig << (3u * (channel - 10u)));
	a->SQR1 = channel << ADC_SQR1_SQ1_Pos;                       /* L = 0: one conversion */
	a->CFGR2 = ADC_CFGR2_ROVSE | (3u << ADC_CFGR2_OVSR_Pos);     /* x 16, no shift */
	a->CFGR = ADC_CFGR_JQDIS | (13u << ADC_CFGR_EXTSEL_Pos)      /* TIM6_TRGO, rising */
	        | ADC_CFGR_EXTEN_0 | ADC_CFGR_OVRMOD;
	a->ISR = ADC_ISR_OVR | ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_EOSMP;
}

bool wait_eoc(ADC_TypeDef *a)
{
	for (uint32_t i = 0; i < 400u; i++) {
		if ((a->ISR & ADC_ISR_EOC) != 0u) {
			return true;
		}
	}
	return false;
}

}

void on_adc1()
{
	if ((ADC1->ISR & ADC_ISR_EOC) == 0u) {
		return;
	}
	const uint16_t b = static_cast<uint16_t>(ADC1->DR);
	const bool ok = wait_eoc(ADC2);
	const uint16_t e = static_cast<uint16_t>(ADC2->DR);
	const uint32_t ovr = (ADC1->ISR | ADC2->ISR) & ADC_ISR_OVR;
	if (!ok || ovr != 0u) {
		ADC1->ISR = ADC_ISR_OVR;
		ADC2->ISR = ADC_ISR_OVR;
		g_errors.fetch_add(1u, std::memory_order_relaxed);
	}

	const uint32_t i = g_i;
	g_buf[g_w][kE][i] = e;
	g_buf[g_w][kB][i] = b;

	/* VREFINT and the sensor, injected on ADC1 in the idle 115 us before the next
	   trigger: 26 us. Started here, read one sample later. */
	const uint32_t k = i % kInjEvery;
	if (k == 0u) {
		ADC1->ISR = ADC_ISR_JEOC | ADC_ISR_JEOS;
		cr_write(ADC1, 0, ADC_CR_JADSTART);
	} else if (k == 1u && (ADC1->ISR & ADC_ISR_JEOS) != 0u) {
		g_vr_acc += ADC1->JDR1;
		g_ts_acc += ADC1->JDR2;
		g_inj_n++;
	}

	g_i = i + 1u;
	if (g_i < kBlock) {
		return;
	}
	g_i = 0;
	if (g_inj_n != 0u) {
		g_vr_mean.store(g_vr_acc * 16u / g_inj_n, std::memory_order_relaxed);
		g_ts_mean.store(g_ts_acc * 16u / g_inj_n, std::memory_order_relaxed);
	}
	g_vr_acc = 0;
	g_ts_acc = 0;
	g_inj_n = 0;
	if (g_ready.load(std::memory_order_acquire) < 0) {
		g_ready_index = g_index;
		g_ready.store(static_cast<int32_t>(g_w), std::memory_order_release);
		g_w ^= 1u;
	} else {
		g_missed.fetch_add(1u, std::memory_order_relaxed);   /* write over the same buffer */
	}
	g_index++;
}

void init()
{
	__HAL_RCC_GPIOA_CLK_ENABLE();
	GPIO_InitTypeDef g = {};
	g.Mode = GPIO_MODE_ANALOG_ADC_CONTROL;   /* also closes the ADC switch (ASCR) */
	g.Pull = GPIO_NOPULL;
	g.Pin = GPIO_PIN_0;                      /* PA0 = A0; PB0 in pga::init() */
	HAL_GPIO_Init(GPIOA, &g);

	__HAL_RCC_ADC_CLK_ENABLE();
	ADC123_COMMON->CCR = ADC_CCR_CKMODE | ADC_CCR_VREFEN | ADC_CCR_TSEN;   /* CKMODE 11 = HCLK / 4 */

	setup(ADC1, kChB);
	setup(ADC2, kChE);

	ADC1->SMPR1 |= kSmp247 << (3u * kChVref);
	ADC1->SMPR2 |= kSmp247 << (3u * (kChTemp - 10u));
	ADC1->JSQR = (1u << ADC_JSQR_JL_Pos) | (kChVref << ADC_JSQR_JSQ1_Pos)
	           | (kChTemp << ADC_JSQR_JSQ2_Pos);          /* JEXTEN 00: software start */

	ADC1->IER = ADC_IER_EOCIE;
	HAL_NVIC_SetPriority(ADC1_2_IRQn, 1, 0);
	HAL_NVIC_EnableIRQ(ADC1_2_IRQn);
	cr_write(ADC2, 0, ADC_CR_ADSTART);
	cr_write(ADC1, 0, ADC_CR_ADSTART);
}

bool take(Block &b)
{
	const int32_t r = g_ready.load(std::memory_order_acquire);
	if (r < 0) {
		return false;
	}
	for (uint32_t c = 0; c < kNch; c++) {
		b.ch[c] = g_buf[r][c];
	}
	b.index = g_ready_index;
	return true;
}

void release()
{
	g_ready.store(-1, std::memory_order_release);
}

uint32_t missed() { return g_missed.load(std::memory_order_relaxed); }
uint32_t errors() { return g_errors.load(std::memory_order_relaxed); }

float vdda()
{
	const uint32_t m = g_vr_mean.load(std::memory_order_relaxed);
	return (m == 0u) ? 3.3f : 3.0f * static_cast<float>(*kVrefCal) * 16.0f / static_cast<float>(m);
}

float temp_c()
{
	const float t30 = static_cast<float>(*kTs30);
	const float t110 = static_cast<float>(*kTs110);
	const float raw = static_cast<float>(g_ts_mean.load(std::memory_order_relaxed)) / 16.0f * vdda() / 3.0f;
	return 30.0f + 80.0f * (raw - t30) / (t110 - t30);
}

}

extern "C" void ADC1_2_IRQHandler(void)
{
	acq::on_adc1();
}
