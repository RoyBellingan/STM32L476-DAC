#include "wave.hpp"

#include "main.h"

#include <cstring>

extern "C" uint32_t _sidata, _sdata, _edata;

namespace wave {
namespace {

using t19::kBlock;

constexpr uint32_t kSlotBytes = kSlotPages * kPage;
constexpr uint32_t kChBytes = kBlock * 2u;

/* [E, B] of the first second: start of SRAM2, which the linker script leaves
   empty (the mailbox is at its top). The second one does not fit there. */
uint16_t (*const g_first)[kBlock] = reinterpret_cast<uint16_t (*)[kBlock]>(0x1000'0000u);
uint16_t g_second[2][kBlock];

uint32_t g_used;
bool     g_ok;
bool     g_armed;
uint32_t g_wait;
uint32_t g_got;
Hdr      g_hdr;

bool blank(uint32_t addr, uint32_t len)
{
	for (uint32_t a = addr; a < addr + len; a += 4u) {
		if (*reinterpret_cast<const volatile uint32_t *>(a) != 0xFFFFFFFFu) {
			return false;
		}
	}
	return true;
}

/* len: a multiple of 8. The program runs from the same bank, so the core stops
   for about 85 us per 8 bytes. The ADC interrupt has 200 us, no sample is lost. */
bool program(uint32_t addr, const void *src, uint32_t len)
{
	const uint8_t *p = static_cast<const uint8_t *>(src);
	for (uint32_t i = 0; i < len; i += 8u) {
		uint64_t dw;
		std::memcpy(&dw, p + i, 8u);
		if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + i, dw) != HAL_OK) {
			return false;
		}
	}
	return std::memcmp(reinterpret_cast<const void *>(addr), src, len) == 0;
}

bool store()
{
	const uint32_t slot = kBase + g_used * kSlotBytes;
	g_used++;                            /* a failed slot is not used again */
	uint32_t a = slot + sizeof(Hdr);
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
	bool ok = HAL_FLASH_Unlock() == HAL_OK;
	for (uint32_t c = 0; c < 2u; c++) {
		ok = ok && program(a, g_first[c], kChBytes);
		ok = ok && program(a + kChBytes, g_second[c], kChBytes);
		a += 2u * kChBytes;
	}
	/* The header last: a waveform cut by a power loss has none. */
	g_hdr.data_crc = t19::crc32(reinterpret_cast<const void *>(slot + sizeof(Hdr)), 4u * kChBytes);
	g_hdr.crc = t19::crc32(&g_hdr, offsetof(Hdr, crc));
	ok = ok && program(slot, &g_hdr, sizeof(Hdr));
	(void)HAL_FLASH_Lock();
	return ok;
}

}

Hdr head(const acq::Block &b, const t19::Rec &r, uint32_t n)
{
	Hdr h = {};
	h.magic = kMagic;
	h.boot = r.boot;
	h.mark = r.mark;
	h.t_s = b.index;
	h.n = n;
	h.fs_hz = static_cast<float>(t19::kFsHz);
	h.vdda_mv = r.vdda_mv;
	h.gain = static_cast<uint16_t>(t19::kGain);
	return h;
}

void init()
{
	const uint32_t end = reinterpret_cast<uint32_t>(&_sidata)
	                   + (reinterpret_cast<uint32_t>(&_edata) - reinterpret_cast<uint32_t>(&_sdata));
	g_ok = end <= kBase;                 /* never over the program */
	g_used = kSlots;
	while (g_used != 0u && blank(kBase + (g_used - 1u) * kSlotBytes, kSlotBytes)) {
		g_used--;
	}
}

uint32_t used() { return g_used; }

void arm()
{
	g_armed = g_ok && g_used < kSlots;
	g_wait = kSettle;
	g_got = 0;
}

bool on_block(const acq::Block &b, const t19::Rec &r, bool hands)
{
	if (!g_armed) {
		return false;
	}
	if (hands) {
		g_wait = kSettle;
		g_got = 0;
		return false;
	}
	if (g_wait != 0u) {
		g_wait--;
		return false;
	}
	if (g_got != 0u && b.index != g_hdr.t_s + 1u) {
		g_got = 0;                       /* a block was lost: the two would not join */
	}
	uint16_t (*dst)[kBlock] = (g_got == 0u) ? g_first : g_second;
	std::memcpy(dst[0], b.ch[t19::kE], kChBytes);
	std::memcpy(dst[1], b.ch[t19::kB], kChBytes);
	if (g_got == 0u) {
		g_hdr = head(b, r, kBlocks * kBlock);
		g_got = 1;
		return false;
	}
	g_armed = false;
	return store();
}

bool erase()
{
	if (!g_ok) {
		return false;
	}
	g_armed = false;
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
	bool ok = HAL_FLASH_Unlock() == HAL_OK;
	for (uint32_t p = 0; ok && p < kSlots * kSlotPages; p++) {
		if (blank(kBase + p * kPage, kPage)) {
			continue;
		}
		FLASH_EraseInitTypeDef e = {};
		e.TypeErase = FLASH_TYPEERASE_PAGES;
		e.Banks = FLASH_BANK_1;
		e.Page = (kBase - FLASH_BASE) / kPage + p;
		e.NbPages = 1;
		uint32_t bad = 0;
		ok = HAL_FLASHEx_Erase(&e, &bad) == HAL_OK;
	}
	(void)HAL_FLASH_Lock();
	init();
	return ok && g_used == 0u;
}

}
