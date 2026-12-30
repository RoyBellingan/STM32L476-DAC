#include "utc.hpp"

#include "caldate.hpp"
#include "ff.h"
#include "main.h"

namespace utc {
namespace {

constexpr uint32_t kSet  = 0x54313921u;      /* in BKP0R: the time was set. A power loss clears it */
constexpr uint32_t kMin  = 1767225600u;      /* 2026-01-01 */
constexpr uint32_t kMax  = 4102444800u;      /* 2100-01-01: the RTC has two digits for the year */
constexpr uint32_t kPrer = (127u << RTC_PRER_PREDIV_A_Pos) | 255u;      /* 32768 / 128 / 256 = 1 Hz */

bool g_ok;

bool wait_isr(uint32_t bit)
{
	const uint32_t t0 = HAL_GetTick();
	while ((RTC->ISR & bit) == 0u) {
		if (HAL_GetTick() - t0 > 100u) {
			return false;
		}
	}
	return true;
}

}

void init()
{
	if ((RCC->BDCR & RCC_BDCR_LSERDY) == 0u) {
		return;
	}
	HAL_PWR_EnableBkUpAccess();
	if ((RCC->BDCR & RCC_BDCR_RTCSEL) == 0u) {               /* can be written once per backup reset */
		MODIFY_REG(RCC->BDCR, RCC_BDCR_RTCSEL, RCC_BDCR_RTCSEL_0);
	}
	if ((RCC->BDCR & RCC_BDCR_RTCSEL) != RCC_BDCR_RTCSEL_0) {
		return;
	}
	SET_BIT(RCC->BDCR, RCC_BDCR_RTCEN);
	g_ok = true;
	if (RTC->BKP0R == kSet) {
		(void)wait_isr(RTC_ISR_RSF);     /* TR and DR are old until then */
	}
}

bool set(uint32_t unix_s)
{
	if (!g_ok || unix_s < kMin || unix_s >= kMax) {
		return false;
	}
	const t19::Cal c = t19::from_unix(unix_s);
	RTC->WPR = 0xCAu;
	RTC->WPR = 0x53u;
	RTC->BKP0R = 0u;
	RTC->ISR = ~static_cast<uint32_t>(RTC_ISR_RSF) | RTC_ISR_INIT;      /* the flags are cleared by a 0 */
	bool ok = wait_isr(RTC_ISR_INITF);
	if (ok) {
		CLEAR_BIT(RTC->CR, RTC_CR_FMT);
		RTC->PRER = kPrer & RTC_PRER_PREDIV_S;                   /* two writes, RM0351 38.3.7 */
		RTC->PRER = kPrer;
		RTC->TR = t19::bcd(c.hour) << 16 | t19::bcd(c.minute) << 8 | t19::bcd(c.second);
		RTC->DR = t19::bcd(c.year - 2000u) << 16 | c.weekday << 13 | t19::bcd(c.month) << 8 | t19::bcd(c.day);
	}
	RTC->ISR = ~static_cast<uint32_t>(RTC_ISR_RSF | RTC_ISR_INIT);
	ok = ok && wait_isr(RTC_ISR_RSF);
	if (ok) {
		RTC->BKP0R = kSet;
	}
	RTC->WPR = 0xFFu;
	return ok;
}

uint32_t now()
{
	if (!g_ok || RTC->BKP0R != kSet) {
		return 0;
	}
	const uint32_t tr = RTC->TR;                             /* locks DR until DR is read */
	const uint32_t dr = RTC->DR;
	return t19::to_unix({.year = 2000u + t19::unbcd(dr >> 16 & 0xFFu), .month = t19::unbcd(dr >> 8 & 0x1Fu),
	                     .day = t19::unbcd(dr & 0x3Fu), .hour = t19::unbcd(tr >> 16 & 0x3Fu),
	                     .minute = t19::unbcd(tr >> 8 & 0x7Fu), .second = t19::unbcd(tr & 0x7Fu), .weekday = 0});
}

}

/* The date of the files on the card. Without a time: 2026-01-01. */
extern "C" DWORD get_fattime(void)
{
	const uint32_t t = utc::now();
	const t19::Cal c = t19::from_unix(t != 0u ? t : 1767225600u);
	return (c.year - 1980u) << 25 | c.month << 21 | c.day << 16 | c.hour << 11 | c.minute << 5 | c.second / 2u;
}
