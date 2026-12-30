#ifndef T19_CALDATE_HPP
#define T19_CALDATE_HPP

#include <chrono>
#include <cstdint>

/* Seconds since 1970 (UTC) <-> date and time. No HAL. */
namespace t19 {

struct Cal {
	uint32_t year, month, day, hour, minute, second, weekday;      /* weekday: 1 = Monday ... 7 */
};

inline Cal from_unix(uint32_t t)
{
	using namespace std::chrono;
	const sys_days d{days{t / 86400u}};
	const year_month_day ymd{d};
	const uint32_t s = t % 86400u;
	return {static_cast<uint32_t>(static_cast<int>(ymd.year())), static_cast<unsigned>(ymd.month()),
	        static_cast<unsigned>(ymd.day()), s / 3600u, s / 60u % 60u, s % 60u, weekday{d}.iso_encoding()};
}

inline uint32_t to_unix(const Cal &c)
{
	using namespace std::chrono;
	const sys_days d{year{static_cast<int>(c.year)} / month{c.month} / day{c.day}};
	return static_cast<uint32_t>(d.time_since_epoch().count()) * 86400u + c.hour * 3600u + c.minute * 60u + c.second;
}

constexpr uint32_t bcd(uint32_t v) { return (v / 10u) << 4 | v % 10u; }
constexpr uint32_t unbcd(uint32_t v) { return (v >> 4) * 10u + (v & 0xFu); }

}

#endif
