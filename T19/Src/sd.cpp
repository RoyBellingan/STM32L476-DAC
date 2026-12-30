#include "sd.hpp"

#include "sd_port.hpp"
#include "sdcrc.hpp"

namespace sd {
namespace {

constexpr uint32_t kBlock = 512u;
constexpr uint32_t kBusyMs = 500u;
constexpr uint32_t kTries = 3u;
constexpr uint8_t  kIdle = 0x01u;
constexpr uint8_t  kToken = 0xFEu;

bool g_ready;
bool g_high;                              /* SDHC / SDXC: the address counts blocks, not bytes */
bool g_crc;
Step g_err = Step::kNone;

void deselect()
{
	port::cs(true);
	(void)port::xchg(0xFFu);                    /* the card lets go of DO one byte later */
}

void select()
{
	port::cs(false);
	(void)port::xchg(0xFFu);
}

bool wait_ready()
{
	const uint32_t t0 = port::ms();
	while (port::xchg(0xFFu) != 0xFFu) {
		if (port::ms() - t0 > kBusyMs) {
			return false;
		}
	}
	return true;
}

/* R1, or 0xFF without an answer. The card stays selected. */
uint8_t cmd(uint8_t n, uint32_t arg, bool reselect = true)
{
	if (reselect) {
		deselect();
		select();
	}
	if (n != 0u && !wait_ready()) {
		return 0xFFu;
	}
	uint8_t f[6] = {static_cast<uint8_t>(0x40u | n), static_cast<uint8_t>(arg >> 24),
	                static_cast<uint8_t>(arg >> 16), static_cast<uint8_t>(arg >> 8), static_cast<uint8_t>(arg), 0};
	f[5] = crc7(f, 5);
	for (const uint8_t v : f) {
		(void)port::xchg(v);
	}
	uint8_t r = 0xFFu;
	for (uint32_t i = 0; i < 10u && (r & 0x80u) != 0u; i++) {
		r = port::xchg(0xFFu);
	}
	return r;
}

uint32_t word()
{
	uint32_t v = 0;
	for (uint32_t i = 0; i < 4u; i++) {
		v = v << 8 | port::xchg(0xFFu);
	}
	return v;
}

bool fail(Step s)
{
	g_err = s;
	deselect();
	return false;
}

bool read_once(uint32_t addr, uint8_t *dst)
{
	if (cmd(17, addr) != 0u) {
		return false;
	}
	const uint32_t t0 = port::ms();
	uint8_t tok = 0xFFu;
	while ((tok = port::xchg(0xFFu)) == 0xFFu) {
		if (port::ms() - t0 > 200u) {
			return false;
		}
	}
	if (tok != kToken) {
		return false;
	}
	uint16_t crc = 0;
	for (uint32_t i = 0; i < kBlock; i++) {
		dst[i] = port::xchg(0xFFu);
		crc = crc16(crc, dst[i]);
	}
	const uint32_t hi = port::xchg(0xFFu);
	const uint32_t lo = port::xchg(0xFFu);
	return !g_crc || (hi << 8 | lo) == crc;
}

bool write_once(uint32_t addr, const uint8_t *src)
{
	if (cmd(24, addr) != 0u) {
		return false;
	}
	(void)port::xchg(0xFFu);
	(void)port::xchg(kToken);
	uint16_t crc = 0;
	for (uint32_t i = 0; i < kBlock; i++) {
		(void)port::xchg(src[i]);
		crc = crc16(crc, src[i]);
	}
	(void)port::xchg(static_cast<uint8_t>(crc >> 8));
	(void)port::xchg(static_cast<uint8_t>(crc));
	if ((port::xchg(0xFFu) & 0x1Fu) != 0x05u || !wait_ready()) {
		return false;
	}
	/* The card has taken the block. CMD13 tells if it could also write it. */
	const uint8_t r1 = cmd(13, 0);
	return r1 == 0u && port::xchg(0xFFu) == 0u;
}

}

bool ready() { return g_ready; }
void forget() { g_ready = false; }
Step last_error() { return g_err; }

/* The order of the commands is from BatV1 (App/Src/sd_spi.cpp), tried there on real cards. */
bool init()
{
	g_ready = false;
	g_high = false;
	g_crc = false;
	port::init();
	uint8_t r = 0xFFu;
	for (uint32_t i = 0; i < 8u && r != kIdle; i++) {
		port::cs(true);
		for (uint32_t k = 0; k < 10u; k++) {      /* 80 clocks without CS: into SPI mode */
			(void)port::xchg(0xFFu);
		}
		port::wait(5);
		r = cmd(0, 0);
	}
	if (r != kIdle) {
		return fail(Step::kSilent);
	}
	r = cmd(8, 0x1AAu);
	const bool v2 = r == kIdle;
	if (v2 ? (word() & 0xFFFu) != 0x1AAu : (r & 0x04u) == 0u) {   /* 0x04: a card from before 2006 */
		return fail(Step::kVoltage);
	}
	const uint32_t t0 = port::ms();
	do {
		(void)cmd(55, 0);
		r = cmd(41, v2 ? 0x40FF8000u : 0u, false);
	} while (r != 0u && port::ms() - t0 < 1000u);
	if (r != 0u) {
		return fail(Step::kStart);
	}
	g_crc = cmd(59, 1) == 0u;
	if (v2) {
		if (cmd(58, 0) != 0u) {
			return fail(Step::kSetup);
		}
		g_high = (word() & 0x40000000u) != 0u;
	}
	if (!g_high && cmd(16, kBlock) != 0u) {
		return fail(Step::kSetup);
	}
	deselect();
	port::fast();
	g_err = Step::kNone;
	g_ready = true;
	return true;
}

bool read(uint32_t block, uint8_t *dst)
{
	for (uint32_t i = 0; g_ready && i < kTries; i++) {
		if (read_once(g_high ? block : block * kBlock, dst)) {
			deselect();
			return true;
		}
	}
	return fail(Step::kRead);
}

bool write(uint32_t block, const uint8_t *src)
{
	for (uint32_t i = 0; g_ready && i < kTries; i++) {
		if (write_once(g_high ? block : block * kBlock, src)) {
			deselect();
			return true;
		}
	}
	return fail(Step::kWrite);
}

}
