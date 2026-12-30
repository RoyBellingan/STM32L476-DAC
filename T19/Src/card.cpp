#include "card.hpp"

#include "ff.h"
#include "text.hpp"

#include <cstring>

namespace card {
namespace {

FATFS   g_fs;
bool    g_ok;
FRESULT g_err = FR_OK;

bool put(FIL &f, const void *s, UINT n)
{
	UINT done = 0;
	const FRESULT r = f_write(&f, s, n, &done);
	g_err = (r == FR_OK && done != n) ? FR_DENIED : r;     /* short: the card is full */
	return g_err == FR_OK;
}

bool put(FIL &f, const char *s)
{
	return put(f, s, static_cast<UINT>(std::strlen(s)));
}

bool open(FIL &f, const char *name)
{
	g_err = f_open(&f, name, FA_OPEN_APPEND | FA_WRITE);
	if (g_err != FR_OK) {
		return false;
	}
	return f_size(&f) != 0u || put(f, t19::kHeader);
}

bool add(const t19::Rec *rows, uint32_t n)
{
	FIL  f = {};
	char name[16] = "";
	bool ok = true;
	for (uint32_t i = 0; ok && i < n; i++) {
		char want[sizeof(name)];
		t19::file_name(want, sizeof(want), rows[i]);
		if (std::strcmp(want, name) != 0) {                /* the first row, or a new day */
			if (name[0] != '\0') {
				g_err = f_close(&f);
				ok = g_err == FR_OK;
			}
			std::memcpy(name, want, sizeof(name));
			ok = ok && open(f, name);
		}
		char s[t19::kRowMax];
		t19::row_text(s, sizeof(s), 'L', rows[i]);
		ok = ok && put(f, s);
	}
	if (ok && name[0] != '\0') {
		g_err = f_close(&f);
		ok = g_err == FR_OK;
	}
	return ok;
}

}

bool ok() { return g_ok; }
uint32_t error() { return g_err; }

bool mount()
{
	g_err = f_mount(&g_fs, "", 1);
	g_ok = g_err == FR_OK;
	return g_ok;
}

bool write(const t19::Rec *rows, uint32_t n)
{
	if (!g_ok && !mount()) {
		return false;
	}
	g_ok = add(rows, n);
	return g_ok;
}

bool blob(const t19::Rec &r, const void *head, uint32_t nh, const void *data, uint32_t nd)
{
	if (!g_ok && !mount()) {
		return false;
	}
	FIL  f = {};
	char name[16];
	t19::file_name(name, sizeof(name), r);
	std::strcpy(std::strchr(name, '.'), ".BIN");
	g_err = f_open(&f, name, FA_OPEN_APPEND | FA_WRITE);
	g_ok = g_err == FR_OK && put(f, head, nh) && put(f, data, nd) && (g_err = f_close(&f)) == FR_OK;
	return g_ok;
}

}
