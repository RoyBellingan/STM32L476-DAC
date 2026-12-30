#ifndef T19_CFG_HPP
#define T19_CFG_HPP

#include <cstdint>

/* T19: the clamp as the E electrode, on a floating board.
   Plan: TX_R6 todo/eFieldSensorStudyReview.md, "T19 in detail". */
namespace t19 {

/* SYSCLK with MSI locked to X2 (Loop/Inc/loop_cfg.hpp). Without the crystal the
   sample rate is off by up to 0.6 %: no effect on the phase differences. */
inline constexpr uint32_t kSysclkHz = 79'953'920u;
inline constexpr uint32_t kTimDiv   = 15'991u;             /* TIM6 ARR = 15990 */
inline constexpr double   kFsHz     = static_cast<double>(kSysclkHz) / kTimDiv;   /* 4999.93 */

inline constexpr uint32_t kSpp   = 100u;                   /* samples per period of the DFT bin */
inline constexpr uint32_t kBlock = 5000u;                  /* 1 s, 50 periods */
inline constexpr double   kBinHz = kFsHz / kSpp;           /* 49.9993 */

inline constexpr uint32_t kOvs     = 16u;                  /* ADC oversampling, no shift */
inline constexpr double   kFullRaw = 4095.0 * kOvs;

inline constexpr uint32_t kUartBaud = 460'800u;            /* as LoopSource */

inline constexpr uint32_t kGain = 8u;                      /* OPAMP2 */

/* Channels: index in every array. */
enum : uint32_t { kE = 0, kB = 1, kNch = 2 };

/* Limits for the flags, mV rms at the pin (E: at D12). */
inline constexpr float kEmin = 0.5f;
inline constexpr float kBmin = 2.0f;                       /* 0.09 A with 1:1000 and 22 Ohm. Was 5: a 32 W PSU gives 3.1 */
inline constexpr float kPgaRailMv = 120.0f;                /* PGA output linear from 0.1 V to VDDA - 0.1 V */

}

#endif
