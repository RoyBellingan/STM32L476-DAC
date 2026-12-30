#include "flog.hpp"

#include "main.h"

#include <cstring>

namespace flog {
namespace {

uint32_t g_used;
uint16_t g_boot;
bool     g_ok;

const t19::Rec *at(uint32_t i)
{
	return reinterpret_cast<const t19::Rec *>(kBase + i * sizeof(t19::Rec));
}

bool blank(uint32_t i)
{
	const volatile uint32_t *w = reinterpret_cast<const volatile uint32_t *>(at(i));
	for (uint32_t k = 0; k < sizeof(t19::Rec) / 4u; k++) {
		if (w[k] != 0xFFFFFFFFu) {
			return false;
		}
	}
	return true;
}

}

const t19::Rec *row(uint32_t i)
{
	const t19::Rec *r = at(i);
	if (i >= kRows || (r->magic != t19::kMagic && r->magic != t19::kMagicA && r->magic != t19::kMagicB)
	    || r->crc != t19::crc32(r, offsetof(t19::Rec, crc))) {
		return nullptr;
	}
	return r;
}

void init()
{
	/* RM0351: the bank swap (BFB2) puts bank 2 at 0x08000000. Then this address
	   would be the bank that runs. */
	__HAL_RCC_SYSCFG_CLK_ENABLE();
	const uint32_t kb = *reinterpret_cast<const volatile uint16_t *>(FLASH_SIZE_DATA_REGISTER);
	g_ok = (kb == 1024u) && ((SYSCFG->MEMRMP & SYSCFG_MEMRMP_FB_MODE) == 0u);
	g_used = 0;
	g_boot = 1;
	if (!g_ok) {
		return;
	}
	/* From the end: a row cut by a power loss is not blank, so it is skipped. */
	uint32_t n = kRows;
	while (n != 0u && blank(n - 1u)) {
		n--;
	}
	g_used = n;
	for (uint32_t i = n; i != 0u; i--) {
		const t19::Rec *r = row(i - 1u);
		if (r != nullptr) {
			g_boot = static_cast<uint16_t>(r->boot + 1u);
			break;
		}
	}
}

bool usable() { return g_ok; }
uint32_t used() { return g_used; }
uint16_t boot() { return g_boot; }

void seal(t19::Rec &r)
{
	r.magic = t19::kMagic;
	r.boot = g_boot;
	r.crc = t19::crc32(&r, offsetof(t19::Rec, crc));
}

bool append(const t19::Rec &r)
{
	if (!g_ok || g_used >= kRows) {
		return false;
	}
	uint64_t dw[sizeof(t19::Rec) / 8u];
	std::memcpy(dw, &r, sizeof(dw));
	const uint32_t addr = kBase + g_used * sizeof(t19::Rec);
	g_used++;                            /* a failed row is not used again */
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
	bool ok = HAL_FLASH_Unlock() == HAL_OK;
	for (uint32_t i = 0; ok && i < sizeof(t19::Rec) / 8u; i++) {
		ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + 8u * i, dw[i]) == HAL_OK;
	}
	(void)HAL_FLASH_Lock();
	return ok && std::memcmp(reinterpret_cast<const void *>(addr), &r, sizeof(r)) == 0;
}

bool erase()
{
	if (!g_ok) {
		return false;
	}
	FLASH_EraseInitTypeDef e = {};
	e.TypeErase = FLASH_TYPEERASE_MASSERASE;
	e.Banks = FLASH_BANK_2;              /* never bank 1: the program is there */
	uint32_t bad = 0;
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
	bool ok = HAL_FLASH_Unlock() == HAL_OK;
	ok = ok && HAL_FLASHEx_Erase(&e, &bad) == HAL_OK;
	(void)HAL_FLASH_Lock();
	init();
	return ok && g_used == 0u;
}

}
