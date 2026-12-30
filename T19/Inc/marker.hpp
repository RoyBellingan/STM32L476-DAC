#ifndef T19_MARKER_HPP
#define T19_MARKER_HPP

#include <cstdint>

/* The test marker: D7 shorted to GND by hand, or the blue button. No HAL.
   A wire held by hand opens and closes many times, so one short ends only after
   2 s open. Until then the row is marked "changing" and is not a result. */
namespace t19 {

class Marker {
public:
	static constexpr uint32_t kCloseMs = 50u;
	static constexpr uint32_t kOpenMs  = 2000u;

	/* A short that is already there at the start is not a new test: after a reset
	   in the middle of a change the numbers must not move. */
	explicit Marker(uint32_t now) : last_low_(now), low_since_(now) {}

	/* true once per short */
	bool poll(bool low, uint32_t now)
	{
		if (!low) {
			was_low_ = false;
			if (changing_ && now - last_low_ >= kOpenMs) {
				changing_ = false;
			}
			return false;
		}
		if (!was_low_) {
			was_low_ = true;
			low_since_ = now;
		}
		if (changing_) {
			last_low_ = now;
			return false;
		}
		if (now - low_since_ < kCloseMs) {
			return false;
		}
		changing_ = true;
		last_low_ = now;
		return true;
	}

	bool changing() const { return changing_; }

private:
	uint32_t last_low_;
	uint32_t low_since_;
	bool     was_low_ = false;
	bool     changing_ = true;
};

}

#endif
