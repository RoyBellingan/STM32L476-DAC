/*
  T19: the clamp as the E electrode, on a floating board. The third image of this
  tree. Use, wiring and results: docs/t19/t19.md.
  Plan: TX_R6 todo/eFieldSensorStudyReview.md, "T19 in detail".

    cmake --preset Release && cmake --build build/Release --target T19

  Once per second: phase and amplitude of E (clamp A) and of B (clamp B, the heater
  current), one row in flash bank 2 and one on the serial port. With a card, the rows also go there once a minute, with the UTC time
  (docs/t19/t19.md, "SD card and clock"). It needs no PC: one LiFePO4 cell on 3V3
  or a USB power bank; D7 shorted to GND, or the blue button = new test.
*/
#include "main.h"

#include "acq.hpp"
#include "card.hpp"
#include "dft.hpp"
#include "dht.hpp"
#include "flog.hpp"
#include "marker.hpp"
#include "pga.hpp"
#include "rec.hpp"
#include "sd.hpp"
#include "t19_cfg.hpp"
#include "text.hpp"
#include "utc.hpp"
#include "wave.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <numbers>

extern "C" {
DAC_HandleTypeDef hdac1;
TIM_HandleTypeDef htim6;
UART_HandleTypeDef huart2;
DMA_HandleTypeDef hdma_dac1;
}

void SystemClock_Config();
bool clock_locked_to_lse(void);

namespace {

using namespace t19;

/* For use without the serial port: a programmer reads and writes these words
   while the program runs (tools/t19.py swd ...). Top of SRAM2, which the linker
   script leaves empty. */
struct Mail {
	Rec      last;           /* the row of the last second */
	uint32_t cmd;            /* 0x7E570000 | n; the board writes 0x600D000n or 0x0BAD000n */
	uint32_t used;           /* rows in the log */
	uint32_t utc;            /* the time for Cmd::kTime */
	uint32_t card;           /* 0 = good; else FRESULT << 8 | sd::Step of the last error */
};
constexpr uint32_t kMailAddr = 0x1000'7F00u;
constexpr uint32_t kMailKey  = 0x7E57'0000u;
volatile Mail *const g_mail = reinterpret_cast<volatile Mail *>(kMailAddr);

enum class Cmd : uint32_t { kTestOn = 1, kTestOff = 2, kMark = 3, kErase = 4, kWave = 5, kTime = 6 };

uint16_t g_mark;
uint32_t g_mark_cnt;             /* blocks that still get the "new" flag */
Marker   g_marker(0);
bool     g_changed;              /* the marker was closed during this block */
bool     g_test;
bool     g_live = true;
bool     g_raw;
bool     g_log_bad;

/* --- serial port ------------------------------------------------------------- */

uint8_t g_rx_byte;
char    g_rx[64];
std::atomic<uint32_t> g_rx_w{0};
uint32_t g_rx_r;

void out(const char *s)
{
	(void)HAL_UART_Transmit(&huart2, reinterpret_cast<const uint8_t *>(s),
	                        static_cast<uint16_t>(std::strlen(s)), 100);
}

void print_row(char kind, const Rec &r)
{
	char s[kRowMax];
	row_text(s, sizeof(s), kind, r);
	out(s);
}

/* --- LED: LD2, PA5 ----------------------------------------------------------- */

uint32_t g_led_t0;
uint32_t g_led_n;
uint32_t g_led_solid_until;

void led_poll()
{
	const uint32_t now = HAL_GetTick();
	bool on = g_marker.changing() || static_cast<int32_t>(g_led_solid_until - now) > 0;
	if (!on) {
		const uint32_t dt = now - g_led_t0;      /* n flashes, 40 ms every 200 ms */
		on = (dt / 200u) < g_led_n && (dt % 200u) < 40u;
	}
	HAL_GPIO_WritePin(RUN_LED_GPIO_Port, RUN_LED_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* --- watchdog ---------------------------------------------------------------- */

/* 16 s, on its own 32 kHz clock. Nobody is there to press reset during a run of
   weeks. The clock goes on through this reset. */
void watchdog_start()
{
	SET_BIT(DBGMCU->APB1FZR1, DBGMCU_APB1FZR1_DBG_IWDG_STOP);      /* not while a debugger holds the core */
	IWDG->KR = 0xCCCCu;
	IWDG->KR = 0x5555u;
	IWDG->PR = 6u;                                               /* / 256 */
	IWDG->RLR = 2000u;
	IWDG->KR = 0xAAAAu;
}

void watchdog_feed()
{
	IWDG->KR = 0xAAAAu;
}

/* --- actions ----------------------------------------------------------------- */

void new_mark()
{
	g_mark++;
	g_mark_cnt = 2;
	g_led_solid_until = HAL_GetTick() + 1500u;
}

/* A 50 Hz sine on PA4 = A2, 0.207 V +- 0.1 V, in step with the ADCs. With A2
   wired to D12 and A0, both channels see the same signal. Buffer off:
   its output starts at 0.2 V. */
bool test_signal(bool on)
{
	alignas(4) static uint32_t wave[kSpp];
	if (on == g_test) {
		return true;
	}
	if (!on) {
		(void)HAL_DAC_Stop_DMA(&hdac1, DAC_CHANNEL_1);
		(void)HAL_DAC_DeInit(&hdac1);
		g_test = false;
		return true;
	}
	for (uint32_t i = 0; i < kSpp; i++) {
		const double s = std::sin(2.0 * std::numbers::pi * i / kSpp);
		wave[i] = static_cast<uint32_t>(std::lround((0.207 + 0.1 * s) / 3.3 * 4095.0));
	}
	__HAL_RCC_DMA1_CLK_ENABLE();
	hdac1.Instance = DAC1;
	bool ok = HAL_DAC_Init(&hdac1) == HAL_OK;
	DAC_ChannelConfTypeDef c = {};
	c.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
	c.DAC_Trigger = DAC_TRIGGER_T6_TRGO;
	c.DAC_OutputBuffer = DAC_OUTPUTBUFFER_DISABLE;
	c.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_DISABLE;
	c.DAC_UserTrimming = DAC_TRIMMING_FACTORY;
	ok = ok && HAL_DAC_ConfigChannel(&hdac1, &c, DAC_CHANNEL_1) == HAL_OK;
	ok = ok && HAL_DAC_Start_DMA(&hdac1, DAC_CHANNEL_1, wave, kSpp, DAC_ALIGN_12B_R) == HAL_OK;
	g_test = ok;
	return ok;
}

bool do_erase()
{
	const bool ok = flog::erase() && wave::erase();
	g_log_bad = !ok;
	if (ok) {
		g_mark = 0;
	}
	return ok;
}

bool do_cmd(Cmd c)
{
	switch (c) {
	case Cmd::kTestOn:  return test_signal(true);
	case Cmd::kTestOff: return test_signal(false);
	case Cmd::kMark:    new_mark(); return true;
	case Cmd::kErase:   return do_erase();
	case Cmd::kWave:    wave::arm(); return wave::used() < wave::kSlots;
	case Cmd::kTime:    return utc::set(g_mail->utc);
	}
	return false;
}

void mail_poll()
{
	const uint32_t v = g_mail->cmd;
	if ((v & 0xFFFF0000u) != kMailKey) {
		return;
	}
	const uint32_t n = v & 0xFFFFu;
	const bool ok = do_cmd(static_cast<Cmd>(n));
	g_mail->used = flog::used();
	g_mail->cmd = (ok ? 0x600D0000u : 0x0BAD0000u) | n;
}

/* D7 = PA8. No image of this tree drives it (docs/loop/pins.md), so a short that
   is left there does no harm to another firmware. */
GPIO_TypeDef *const kMarkPort = GPIOA;
constexpr uint16_t  kMarkPin  = GPIO_PIN_8;

void marker_poll()
{
	const bool low = HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_RESET
	              || HAL_GPIO_ReadPin(kMarkPort, kMarkPin) == GPIO_PIN_RESET;
	if (g_marker.poll(low, HAL_GetTick())) {
		new_mark();
	}
	if (low && g_marker.changing()) {
		wave::arm();                     /* the waveform comes after D7 is open again */
	}
	g_changed |= g_marker.changing();
}

/* The number goes on after a reset or a new cell: "test 6" on paper stays test 6. */
uint16_t last_mark()
{
	uint16_t m = 0;                      /* the highest: after a card error older rows come last */
	for (uint32_t i = flog::used(); i-- > 0u;) {
		if (const Rec *r = flog::row(i); r != nullptr) {
			m = std::max(m, r->mark);
		}
	}
	return m;
}

void print_id()
{
	char s[240];
	std::snprintf(s, sizeof(s),
	              "T19 rev=%s lse=%d boot=%u mark=%u log=%lu/%lu waves=%lu/%lu usable=%d missed=%lu adc_err=%lu test=%d "
	              "vdda=%.3f temp=%.1f card=%s utc=%lu\r\n",
	              LOOP_GIT_REV, clock_locked_to_lse() ? 1 : 0, flog::boot(), g_mark,
	              static_cast<unsigned long>(flog::used()), static_cast<unsigned long>(flog::kRows),
	              static_cast<unsigned long>(wave::used()), static_cast<unsigned long>(wave::kSlots),
	              flog::usable() ? 1 : 0, static_cast<unsigned long>(acq::missed()),
	              static_cast<unsigned long>(acq::errors()), g_test ? 1 : 0,
	              static_cast<double>(acq::vdda()), static_cast<double>(acq::temp_c()),
	              card::ok() ? "ok" : "none", static_cast<unsigned long>(utc::now()));
	out(s);
}

void do_line(const char *l)
{
	const auto is = [l](const char *w) { return std::strcmp(l, w) == 0; };
	if (is("")) {
		return;
	}
	if (is("id")) {
		print_id();
	} else if (is("hdr")) {
		out(kHeader);
	} else if (is("live on") || is("live off")) {
		g_live = is("live on");
		out("ok\r\n");
	} else if (is("raw")) {
		g_raw = true;
	} else if (is("dump")) {
		/* About 25 s for a full log. No rows are measured meanwhile. */
		uint32_t bad = 0;
		const uint32_t n = flog::used();
		out(kHeader);
		for (uint32_t i = 0; i < n; i++) {
			watchdog_feed();
			const Rec *r = flog::row(i);
			if (r != nullptr) {
				print_row('L', *r);
			} else {
				bad++;
			}
		}
		char s[60];
		std::snprintf(s, sizeof(s), "#end rows=%lu bad=%lu\r\n", static_cast<unsigned long>(n - bad),
		              static_cast<unsigned long>(bad));
		out(s);
	} else if (is("erase yes")) {
		out(do_erase() ? "ok erased\r\n" : "error: erase\r\n");
	} else if (is("wave")) {
		wave::arm();
		out("ok\r\n");
	} else if (is("mark")) {
		new_mark();
		out("ok\r\n");
	} else if (std::strncmp(l, "time ", 5) == 0) {
		out(utc::set(std::strtoul(l + 5, nullptr, 10)) ? "ok\r\n" : "error: time\r\n");
	} else if (is("test on") || is("test off")) {
		out(test_signal(is("test on")) ? "ok\r\n" : "error: dac\r\n");
	} else {
		out("commands: id | hdr | live on|off | raw | dump | erase yes | mark | wave | time UNIX | test on|off\r\n");
	}
}

void uart_poll()
{
	static char line[40];
	static uint32_t n;
	while (g_rx_r != g_rx_w.load(std::memory_order_acquire)) {
		const char c = g_rx[g_rx_r % sizeof(g_rx)];
		g_rx_r++;
		if (c == '\r' || c == '\n') {
			line[n] = '\0';
			n = 0;
			do_line(line);
		} else if (n < sizeof(line) - 1u) {
			line[n++] = c;
		}
	}
}

/* --- one block --------------------------------------------------------------- */

uint16_t sat16(double v)
{
	return static_cast<uint16_t>(v < 0.0 ? 0.0 : (v > 65535.0 ? 65535.0 : v + 0.5));
}

/* The rows of one minute wait here for the card: one write a minute, not sixty. */
constexpr uint32_t kMinute = 60u;
Rec      g_rows[kMinute];
uint32_t g_rows_n;
uint32_t g_card_blocks;          /* blocks that still get the "card" flag */
dht::Air g_air;                  /* read once a minute, together with the card */

/* Flash holds one row a minute, the first rows of a test (after a reset the test number
   comes from there) and the self test. While the card does not work, it gets every row. */
bool spare(const Rec &r)
{
	return r.t_s % kMinute == 0u || (r.flags & (kFlagNew | kFlagTest | kFlagNoCard)) != 0u;
}

void to_flash(const Rec &r)
{
	if (!flog::append(r)) {
		g_log_bad = true;
	}
}

/* The samples of block b: the waveform of the last second of the minute. */
void wave_to_card(const acq::Block &b, const Rec &q)
{
	static_assert(kE == 0u && kB == 1u && kNch == 2u);       /* E and B in one piece, as in the file */
	wave::Hdr h = wave::head(b, q, kBlock);
	h.data_crc = crc32(b.ch[kE], 4u * kBlock);
	h.crc = crc32(&h, offsetof(wave::Hdr, crc));
	(void)card::blob(q, &h, sizeof(h), b.ch[kE], 4u * kBlock);
}

void store(const acq::Block &b, const Rec &q)
{
	if (spare(q)) {
		to_flash(q);
	}
	g_rows[g_rows_n++] = q;
	if (g_rows_n < kMinute) {
		return;
	}
	const uint32_t t0 = HAL_GetTick();
	g_air = dht::read();
	if (!card::write(g_rows, g_rows_n)) {
		for (const Rec &r : g_rows) {
			if (!spare(r)) {                     /* the others are there already */
				to_flash(r);
			}
		}
	} else {
		wave_to_card(b, q);
	}
	g_rows_n = 0;
	g_card_blocks = 1u + (HAL_GetTick() - t0) / 1000u;
}

void process(const acq::Block &b)
{
	static uint32_t prev_index;
	static bool     prev_b;
	static double   prev_ph;
	static uint32_t prev_err;

	dft::Ch r[kNch];
	dft::analyze(b.ch, kNch, kBlock, kSpp, r);

	const double vdda_mv = static_cast<double>(acq::vdda()) * 1000.0;
	const double mv = vdda_mv / kFullRaw;             /* mV at the ADC pin per raw unit */
	constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

	Rec q = {};
	q.mark = g_mark;
	q.t_s = b.index;
	q.temp_c10 = static_cast<int16_t>(std::lround(acq::temp_c() * 10.0f));
	q.vdda_mv = sat16(vdda_mv);
	q.missed = sat16(acq::missed());
	q.e_mv = static_cast<float>(r[kE].a1 * mv / kGain);
	q.b_mv = static_cast<float>(r[kB].a1 * mv);
	q.air_c10 = g_air.c10;
	q.rh10 = g_air.rh10;
	q.e_rest_mv = static_cast<float>(r[kE].rest * mv / kGain);
	q.b_rest_mv = static_cast<float>(r[kB].rest * mv);
	q.e_dc_mv = sat16(r[kE].mean * mv);
	q.e_pk_mv = sat16(std::fmax(r[kE].vmax - r[kE].mean, r[kE].mean - r[kE].vmin) * mv);

	const bool has_e = q.e_mv >= kEmin;
	const bool has_b = q.b_mv >= kBmin;
	uint32_t f = 0;
	f |= (r[kE].vmin * mv < kPgaRailMv || r[kE].vmax * mv > vdda_mv - kPgaRailMv) ? kFlagEClip : 0u;
	f |= has_e ? 0u : kFlagELow;
	f |= has_b ? 0u : kFlagNoB;
	f |= (r[kB].vmin < 10u * kOvs || r[kB].vmax > 4085u * kOvs) ? kFlagBClip : 0u;
	f |= g_test ? kFlagTest : 0u;
	f |= clock_locked_to_lse() ? 0u : kFlagNoLse;
	if (g_mark_cnt != 0u) {
		g_mark_cnt--;
		f |= kFlagNew;
	}
	if (g_card_blocks != 0u) {
		g_card_blocks--;
		f |= kFlagCard;
	}
	f |= card::ok() ? 0u : kFlagNoCard;
	const bool hands = g_changed;
	f |= hands ? kFlagChange : 0u;
	g_changed = false;
	const uint32_t err = acq::errors();
	f |= (err != prev_err) ? kFlagAdcErr : 0u;
	prev_err = err;
	q.flags = static_cast<uint16_t>(f);

	q.eb = (has_e && has_b) ? static_cast<float>(dft::wrap(r[kE].ph - r[kB].ph)) : kNan;
	q.utc = utc::now();

	/* The block is a whole number of periods of the bin, so the reference phase
	   moves by 2 pi (f - bin) T from block to block. */
	q.f_hz = kNan;
	if (has_b) {
		if (prev_b && b.index == prev_index + 1u) {
			const double d = dft::wrap(r[kB].ph - prev_ph);
			q.f_hz = static_cast<float>(kBinHz + d / (2.0 * std::numbers::pi) * kFsHz / kBlock);
		}
		prev_ph = r[kB].ph;
	}
	prev_b = has_b;
	prev_index = b.index;

	flog::seal(q);
	store(b, q);
	uint32_t w[sizeof(Rec) / 4u];
	std::memcpy(w, &q, sizeof(w));
	volatile uint32_t *dst = reinterpret_cast<volatile uint32_t *>(kMailAddr);
	for (uint32_t i = 0; i < sizeof(Rec) / 4u; i++) {
		dst[i] = w[i];
	}
	g_mail->used = flog::used();
	g_mail->card = card::ok() ? 0u : card::error() << 8 | static_cast<uint32_t>(sd::last_error());
	if (wave::on_block(b, q, hands)) {
		g_led_solid_until = HAL_GetTick() + 1500u;      /* solid once more: the waveform is saved */
	}

	g_led_t0 = HAL_GetTick();
	g_led_n = !card::ok() ? (g_log_bad ? 4u : 5u) : ((f & (kFlagEClip | kFlagELow)) != 0u) ? 3u : !has_b ? 2u : 1u;

	if (g_live) {
		print_row('D', q);
	}
	if (g_raw) {
		g_raw = false;
		out("#raw i,e,b (sum of 16 conversions)\r\n");
		for (uint32_t i = 0; i < 2u * kSpp; i++) {
			char s[48];
			std::snprintf(s, sizeof(s), "R,%lu,%u,%u\r\n", static_cast<unsigned long>(i), b.ch[kE][i],
			              b.ch[kB][i]);
			out(s);
		}
	}
}

/* --- start ------------------------------------------------------------------- */

void gpio_init()
{
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_GPIOC_CLK_ENABLE();
	GPIO_InitTypeDef g = {};
	g.Pin = RUN_LED_Pin;
	g.Mode = GPIO_MODE_OUTPUT_PP;
	g.Pull = GPIO_NOPULL;
	g.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(RUN_LED_GPIO_Port, &g);
	g.Pin = USER_BTN_Pin;
	g.Mode = GPIO_MODE_INPUT;
	g.Pull = GPIO_PULLUP;
	HAL_GPIO_Init(USER_BTN_GPIO_Port, &g);
	g.Pin = kMarkPin;
	HAL_GPIO_Init(kMarkPort, &g);
}

void usart2_init()
{
	huart2.Instance = USART2;
	huart2.Init.BaudRate = kUartBaud;
	huart2.Init.WordLength = UART_WORDLENGTH_8B;
	huart2.Init.StopBits = UART_STOPBITS_1;
	huart2.Init.Parity = UART_PARITY_NONE;
	huart2.Init.Mode = UART_MODE_TX_RX;
	huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
	huart2.Init.OverSampling = UART_OVERSAMPLING_16;
	huart2.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
	huart2.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
	if (HAL_UART_Init(&huart2) != HAL_OK) {
		Error_Handler();
	}
	/* A pull-up on RX: nothing drives it when the ST-LINK part has no USB. */
	MODIFY_REG(GPIOA->PUPDR, GPIO_PUPDR_PUPD3, GPIO_PUPDR_PUPD3_0);
	HAL_NVIC_SetPriority(USART2_IRQn, 0, 0);
	(void)HAL_UART_Receive_IT(&huart2, &g_rx_byte, 1);
}

void tim6_init()
{
	htim6.Instance = TIM6;
	htim6.Init.Prescaler = 0;
	htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
	htim6.Init.Period = kTimDiv - 1u;
	htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
	TIM_MasterConfigTypeDef m = {};
	m.MasterOutputTrigger = TIM_TRGO_UPDATE;
	m.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
	if (HAL_TIM_Base_Init(&htim6) != HAL_OK
	    || HAL_TIMEx_MasterConfigSynchronization(&htim6, &m) != HAL_OK) {
		Error_Handler();
	}
}

/* Blue button held for 3 s at the start: erase the log. The LED flickers when it
   is done, until the button is released. For use without a PC. */
void erase_if_held()
{
	const uint32_t t0 = HAL_GetTick();
	while (HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_RESET) {
		if (HAL_GetTick() - t0 >= 3000u) {
			(void)do_erase();
			while (HAL_GPIO_ReadPin(USER_BTN_GPIO_Port, USER_BTN_Pin) == GPIO_PIN_RESET) {
				HAL_GPIO_TogglePin(RUN_LED_GPIO_Port, RUN_LED_Pin);
				HAL_Delay(60);
			}
		}
	}
	HAL_Delay(50);
}

}

int main()
{
	HAL_Init();
	SystemClock_Config();
	gpio_init();
	usart2_init();
	utc::init();
	flog::init();
	wave::init();
	(void)card::mount();
	g_log_bad = !flog::usable();
	g_mail->cmd = 0;
	g_mail->used = flog::used();
	erase_if_held();
	g_mark = last_mark();
	g_marker = Marker(HAL_GetTick());

	tim6_init();
	pga::init();
	(void)pga::set_gain(kGain, false);
	acq::init();
	SET_BIT(TIM6->CR1, TIM_CR1_CEN);

	print_id();
	out(kHeader);
	watchdog_start();
	for (;;) {
		acq::Block b;
		if (acq::take(b)) {
			process(b);
			acq::release();
			watchdog_feed();             /* only here: it also bites when no samples come */
		}
		uart_poll();
		mail_poll();
		marker_poll();
		led_poll();
		/* No __WFI() here. With the core asleep the ST-LINK reads zeros from flash and
		   RAM, also with DBG_SLEEP set (seen 2026-12-27), and tools/t19.py --swd reads
		   the log while the program runs. */
	}
}

extern "C" void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
	if (huart == &huart2) {
		const uint32_t w = g_rx_w.load(std::memory_order_relaxed);
		g_rx[w % sizeof(g_rx)] = static_cast<char>(g_rx_byte);
		g_rx_w.store(w + 1u, std::memory_order_release);
		(void)HAL_UART_Receive_IT(&huart2, &g_rx_byte, 1);
	}
}

extern "C" void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
	if (huart == &huart2) {
		(void)HAL_UART_Receive_IT(&huart2, &g_rx_byte, 1);
	}
}

extern "C" void Error_Handler()
{
	__disable_irq();
	while (true) {
	}
}

#ifdef USE_FULL_ASSERT
extern "C" void assert_failed(uint8_t *file, uint32_t line)
{
	(void)file;
	(void)line;
}
#endif
