#include "text.hpp"

#include "caldate.hpp"

#include <cstdio>
#include <limits>
#include <numbers>

namespace t19 {
namespace {

double val(int16_t v, double unit)
{
	return v == kNone ? std::numeric_limits<double>::quiet_NaN() : v * unit;
}

}

void row_text(char *s, size_t n, char kind, const Rec &r)
{
	constexpr double kDeg = 180.0 / std::numbers::pi;
	const bool is_new = r.magic == kMagic;
	(void)std::snprintf(s, n,
	                    "%c,%u,%u,%lu,0x%03x,%.1f,%u,%u,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%u,%lu,%.1f,%.1f\r\n",
	                    kind, r.boot, r.mark, static_cast<unsigned long>(r.t_s), r.flags,
	                    r.temp_c10 / 10.0, r.vdda_mv, r.missed, static_cast<double>(r.f_hz),
	                    static_cast<double>(r.e_mv), static_cast<double>(r.b_mv),
	                    static_cast<double>(r.e_rest_mv), static_cast<double>(r.b_rest_mv),
	                    r.eb * kDeg, r.e_dc_mv, r.e_pk_mv,
	                    static_cast<unsigned long>(r.magic != kMagicA ? r.utc : 0u),
	                    val(is_new ? r.air_c10 : kNone, 0.1), val(is_new ? r.rh10 : kNone, 0.1));
}

void file_name(char *s, size_t n, const Rec &r)
{
	if (r.utc == 0u) {
		(void)std::snprintf(s, n, "B%04u.CSV", r.boot);
		return;
	}
	const Cal c = from_unix(r.utc);
	(void)std::snprintf(s, n, "%04lu%02lu%02lu.CSV", static_cast<unsigned long>(c.year),
	                    static_cast<unsigned long>(c.month), static_cast<unsigned long>(c.day));
}

}
