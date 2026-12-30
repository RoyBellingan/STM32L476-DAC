/* The clock, the text of a row, and the card: the real card.cpp, sd.cpp, diskio.cpp and
   FatFs against a card made of code, on an image with an MBR and one FAT32 partition.
   Needs mkfs.fat, fsck.fat and mtools.

     gcc -O2 -c -IMiddlewares/FatFs Middlewares/FatFs/ff.c -o build/ff_host.o
     g++ -std=c++23 -O2 -Wall -Wextra -IT19/Inc -IMiddlewares/FatFs T19/test/card_test.cpp \
         T19/Src/{card,diskio,sd,text,rec,dft}.cpp build/ff_host.o -o build/card_test && build/card_test build */
#include "caldate.hpp"
#include "card.hpp"
#include "ff.h"
#include "sd.hpp"
#include "sd_port.hpp"
#include "sdcrc.hpp"
#include "text.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_bad;

void check(bool ok, const char *what)
{
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	g_bad += ok ? 0 : 1;
}

/* --- the card --------------------------------------------------------------- */

struct Card {
	std::vector<uint8_t> mem;
	bool     in = true;
	bool     old = false;            /* SDSC: byte addresses */
	bool     broken = false;         /* takes a block, then CMD13 tells an error */
	uint32_t flip_every = 0;         /* one wrong bit per this many bytes, on both wires */
	uint32_t writes = 0;
	uint64_t us10 = 0;               /* time, 0.1 us */
	uint32_t slow = 0;               /* bytes of busy after a block */

	bool cs = true, spi = false, idle = true, crc = false, app = false, fast = false;
	uint32_t high = 0, n = 0, acmd = 0, waddr = 0;
	uint8_t  frame[6] = {};
	std::deque<uint8_t>  out;
	std::vector<uint8_t> data;
	enum { kCmd, kTok, kData } st = kCmd;

	void power()
	{
		cs = true; spi = false; idle = true; crc = false; app = false;
		high = n = acmd = 0; out.clear(); st = kCmd;
	}

	void block(uint32_t a)
	{
		out.push_back(0xFF);
		out.push_back(0xFE);
		uint16_t c = 0;
		for (uint32_t i = 0; i < 512; i++) {
			out.push_back(mem[a + i]);
			c = sd::crc16(c, mem[a + i]);
		}
		out.push_back(static_cast<uint8_t>(c >> 8));
		out.push_back(static_cast<uint8_t>(c));
	}

	void run()
	{
		const uint32_t c = frame[0] & 0x3Fu;
		const uint32_t arg = static_cast<uint32_t>(frame[1]) << 24 | frame[2] << 16 | frame[3] << 8 | frame[4];
		const bool good = sd::crc7(frame, 5) == frame[5];
		const uint8_t r1 = idle ? 1 : 0;
		const uint64_t a = old ? arg : static_cast<uint64_t>(arg) * 512u;
		const bool was_app = app;
		app = false;
		if (c == 0) {
			if (!good || (!spi && high < 10)) {
				return;                       /* no answer */
			}
			spi = idle = true;
			crc = false;
			acmd = 0;
			out = {0xFF, 0x01};
			return;
		}
		if (!spi) {
			return;
		}
		out.push_back(0xFF);
		if (!good && (crc || c == 8)) {
			out.push_back(static_cast<uint8_t>(r1 | 0x08));
		} else if (c == 8 && !old) {
			out.insert(out.end(), {r1, 0, 0, frame[3], frame[4]});
		} else if (c == 55) {
			app = true;
			out.push_back(r1);
		} else if (c == 41 && was_app) {
			idle = !(++acmd > 20 && (old || (arg & 0x40000000u) != 0u));
			out.push_back(idle ? 1 : 0);
		} else if (c == 59) {
			crc = (arg & 1u) != 0u;
			out.push_back(r1);
		} else if (c == 58) {
			out.insert(out.end(), {r1, static_cast<uint8_t>(old ? 0x80 : 0xC0), 0xFF, 0x80, 0});
		} else if (c == 16 || c == 13) {
			out.push_back(r1);
			if (c == 13) {
				out.push_back(broken ? 0x04 : 0x00);
			}
		} else if ((c == 17 || c == 24) && !idle && a + 512 <= mem.size() && a % 512 == 0) {
			out.push_back(0);
			if (c == 17) {
				block(static_cast<uint32_t>(a));
			} else {
				st = kTok;
				waddr = static_cast<uint32_t>(a);
				data.clear();
			}
		} else {
			out.push_back(static_cast<uint8_t>(r1 | 0x04));
		}
	}

	uint8_t xchg(uint8_t v)
	{
		us10 += fast ? 32 : 256;
		if (!in) {
			return 0xFF;
		}
		if (cs) {
			high++;
			return 0xFF;
		}
		static uint32_t cnt;
		const bool flip = flip_every != 0 && ++cnt % flip_every == 0;
		if (flip && (cnt / flip_every & 1u) != 0u) {
			v ^= 0x10;
		}
		uint8_t r = 0xFF;
		if (!out.empty()) {
			r = out.front();
			out.pop_front();
		}
		if (st == kTok) {
			if (v == 0xFE) {
				st = kData;
			}
		} else if (st == kData) {
			data.push_back(v);
			if (data.size() == 514) {
				uint16_t c = 0;
				for (uint32_t i = 0; i < 512; i++) {
					c = sd::crc16(c, data[i]);
				}
				const bool good = !crc || c == (data[512] << 8 | data[513]);
				out.push_back(good ? 0xE5 : 0xEB);
				if (good && !broken) {
					std::memcpy(&mem[waddr], data.data(), 512);
					writes++;
				}
				out.insert(out.end(), slow, 0x00);
				st = kCmd;
				n = 0;
			}
		} else if (n != 0 || (v & 0xC0) == 0x40) {
			frame[n++] = v;
			if (n == 6) {
				n = 0;
				out.clear();
				run();
			}
		}
		return (flip && (cnt / flip_every & 1u) == 0u) ? r ^ 0x10 : r;
	}
};

Card g_card;

}

namespace sd::port {
void init() { cs(true); g_card.fast = false; }
void fast() { g_card.fast = true; }
void cs(bool high)
{
	if (high) {
		g_card.out.clear();
		g_card.st = Card::kCmd;
		g_card.n = 0;
	}
	g_card.cs = high;
}
uint8_t xchg(uint8_t v) { return g_card.xchg(v); }
uint32_t ms() { return static_cast<uint32_t>(g_card.us10 / 10000); }
void wait(uint32_t t) { g_card.us10 += t * 10000ull; }
}

extern "C" DWORD get_fattime(void) { return (2026u - 1980u) << 25 | 12u << 21 | 30u << 16; }

namespace {

constexpr uint32_t kStart = 2048;        /* first sector of the partition, as on a bought card */
std::string g_dir = "build";
std::string g_img;

std::string sh(const std::string &c)
{
	std::string s;
	std::FILE *p = popen(c.c_str(), "r");
	char b[4096];
	for (size_t n; p != nullptr && (n = std::fread(b, 1, sizeof(b), p)) > 0;) {
		s.append(b, n);
	}
	if (p == nullptr || pclose(p) != 0) {
		s += "<exit code not 0>";
	}
	return s;
}

void save()
{
	std::ofstream(g_img, std::ios::binary).write(reinterpret_cast<const char *>(g_card.mem.data()),
	                                             static_cast<std::streamsize>(g_card.mem.size()));
}

void load()
{
	std::ifstream f(g_img, std::ios::binary);
	std::stringstream s;
	s << f.rdbuf();
	const std::string t = s.str();
	g_card.mem.assign(t.begin(), t.end());
}

void format()
{
	const std::string fat = g_dir + "/card_fat.img";
	(void)sh("rm -f " + fat + "; PATH=$PATH:/usr/sbin:/sbin mkfs.fat -F 32 -s 1 -C " + fat + " 40960");
	std::vector<uint8_t> mbr(kStart * 512u, 0);
	const uint32_t secs = 40960u * 2u;
	uint8_t *e = &mbr[446];
	e[4] = 0x0C;
	std::memcpy(e + 8, &kStart, 4);
	std::memcpy(e + 12, &secs, 4);
	mbr[510] = 0x55;
	mbr[511] = 0xAA;
	std::ofstream(g_img, std::ios::binary).write(reinterpret_cast<const char *>(mbr.data()),
	                                             static_cast<std::streamsize>(mbr.size()));
	(void)sh("cat " + fat + " >> " + g_img);
	load();
}

std::string file(const char *name)
{
	save();
	return sh("mtype -i " + g_img + "@@1M ::" + name + " 2>&1");
}

bool fsck()
{
	save();
	const std::string r = sh("tail -c +$((2048*512+1)) " + g_img + " > " + g_dir + "/card_fat.img; "
	                         "PATH=$PATH:/usr/sbin:/sbin fsck.fat -n " + g_dir + "/card_fat.img 2>&1");
	const bool ok = r.find("<exit") == std::string::npos;
	if (!ok) {
		std::puts(r.c_str());
	}
	return ok;
}

t19::Rec row(uint32_t t, uint32_t utc)
{
	t19::Rec r = {};
	r.magic = t19::kMagic;
	r.boot = 7;
	r.mark = 11;
	r.t_s = t;
	r.utc = utc;
	r.flags = t19::kFlagNew;
	r.temp_c10 = -35;
	r.vdda_mv = 3301;
	r.f_hz = 49.98f;
	r.e_mv = 14.25f;
	r.b_mv = 70.5f;
	r.eb = 1.25f;
	r.air_c10 = r.rh10 = t19::kNone;
	return r;
}

std::string text(const std::vector<t19::Rec> &v, size_t a, size_t b)
{
	std::string s = t19::kHeader;
	for (; a < b; a++) {
		char c[t19::kRowMax];
		t19::row_text(c, sizeof(c), 'L', v[a]);
		s += c;
	}
	return s;
}

bool put(const std::vector<t19::Rec> &v)
{
	bool ok = true;
	for (size_t i = 0; i < v.size(); i += 60) {
		ok = card::write(&v[i], static_cast<uint32_t>(std::min<size_t>(60, v.size() - i))) && ok;
	}
	return ok;
}

void clock_and_text()
{
	bool ok = true;
	for (uint64_t t = 1767225600u; t < 4102444800u; t += 86400u / 2u + 1u) {
		const t19::Cal c = t19::from_unix(static_cast<uint32_t>(t));
		const std::time_t tt = static_cast<std::time_t>(t);
		std::tm g = {};
		gmtime_r(&tt, &g);
		ok = ok && t19::to_unix(c) == t && c.year == g.tm_year + 1900u && c.month == g.tm_mon + 1u
		     && c.day == static_cast<uint32_t>(g.tm_mday) && c.hour == static_cast<uint32_t>(g.tm_hour)
		     && c.minute == static_cast<uint32_t>(g.tm_min) && c.second == static_cast<uint32_t>(g.tm_sec)
		     && c.weekday % 7u == static_cast<uint32_t>(g.tm_wday);
	}
	check(ok, "calendar 2026 - 2099 against the C library");
	for (uint32_t v = 0; v < 100u; v++) {
		ok = ok && t19::unbcd(t19::bcd(v)) == v;
	}
	check(ok && t19::bcd(59) == 0x59u, "BCD");
	const uint8_t c0[5] = {0x40, 0, 0, 0, 0}, c8[5] = {0x48, 0, 0, 1, 0xAA};
	check(sd::crc7(c0, 5) == 0x95 && sd::crc7(c8, 5) == 0x87, "CRC-7 of CMD0 and CMD8");
	uint16_t c = 0;
	for (uint32_t i = 0; i < 512u; i++) {
		c = sd::crc16(c, 0xFF);
	}
	check(c == 0x7FA1, "CRC-16 of a block of 0xFF");
	t19::Rec r = row(4000000000u, 4000000000u);
	r.boot = r.mark = r.missed = r.flags = r.vdda_mv = r.e_dc_mv = r.e_pk_mv = 65535;
	r.f_hz = r.e_mv = r.b_mv = r.e_rest_mv = r.b_rest_mv = -99999.0f;
	r.eb = -3.1415f;
	r.air_c10 = -400;
	r.rh10 = 1000;
	char s[t19::kRowMax];
	t19::row_text(s, sizeof(s), 'L', r);
	check(std::strlen(s) + 20 < sizeof(s) && std::strstr(s, "4000000000,-40.0,100.0\r\n") != nullptr, "the longest row fits");
}

void card_good(bool old)
{
	g_card = Card{};
	g_card.old = old;
	format();
	std::vector<t19::Rec> v;
	/* 100 s without a time, then 23:58:20 UTC until after midnight */
	for (uint32_t i = 0; i < 400; i++) {
		v.push_back(row(i, i < 100 ? 0 : 1798675100u + i - 100));
	}
	check(card::mount() && put(v), old ? "old card (SDSC): write 400 rows" : "write 400 rows");
	check(file("B0007.CSV") == text(v, 0, 100), "rows without a time: file by start number");
	check(file("20261230.CSV") == text(v, 100, 200), "first day");
	check(file("20261231.CSV") == text(v, 200, 400), "the row of 00:00:00 starts the next file");
	check(fsck(), "fsck.fat finds nothing");
	(void)sh("mcopy -n -o -i " + g_img + "@@1M ::20261231.CSV " + g_dir + "/card_day.csv");      /* for t19.py report */
	/* a reset: the same file goes on, without a second header */
	g_card.power();
	sd::forget();
	const std::vector<t19::Rec> w(v.begin() + 300, v.begin() + 360);
	std::string want = text(v, 200, 400);
	want += text(w, 0, 60).substr(std::strlen(t19::kHeader));
	check(card::mount() && put(w) && file("20261231.CSV") == want, "after a reset the file goes on");
	std::string d(20000, 0), h(32, 'h'), all;
	bool ok = true;
	for (uint32_t i = 0; i < 5; i++) {
		for (size_t k = 0; k < d.size(); k++) {
			d[k] = static_cast<char>(k * 7u + k / 256u + i);
		}
		ok = ok && card::blob(v[250], h.data(), 32, d.data(), 20000) && put(w);
		all += h + d;
		want += text(w, 0, 60).substr(std::strlen(t19::kHeader));
	}
	check(ok && file("20261231.BIN") == all && file("20261231.CSV") == want, "5 waveforms between the rows: both files right");
	check(card::blob(v[5], h.data(), 32, d.data(), 20000) && file("B0007.BIN") == h + d, "a waveform without a time");
	check(fsck(), "fsck.fat finds nothing");
}

void card_bad()
{
	std::vector<t19::Rec> v;
	for (uint32_t i = 0; i < 60; i++) {
		v.push_back(row(i, 1798646400u + i));
	}
	const std::string once = text(v, 0, 60);
	const std::string rows = once.substr(std::strlen(t19::kHeader));

	g_card = Card{};
	format();
	g_card.in = false;
	check(!card::mount() && !card::ok() && sd::last_error() == sd::Step::kSilent, "no card: error, kSilent");
	const uint64_t t0 = g_card.us10;
	check(!put(v) && g_card.us10 - t0 < 3000000u, "no card: a try takes less than 0.3 s");
	g_card.in = true;
	check(put(v) && card::ok() && file("20261230.CSV") == once, "card put in later: works by itself");
	g_card.in = false;
	check(!put(v) && !card::ok(), "card taken out: error");
	g_card.power();
	g_card.in = true;
	check(put(v) && file("20261230.CSV") == once + rows, "and in again: the file goes on");
	check(fsck(), "fsck.fat finds nothing");

	const uint32_t before = g_card.writes;
	const uint64_t t1 = g_card.us10;
	check(put(v), "one more minute");
	std::printf("     one minute of rows: %u blocks, %.0f ms on the wire\n", g_card.writes - before,
	            static_cast<double>(g_card.us10 - t1) / 10000.0);

	const std::string big(20000, 'x');
	const uint64_t t2 = g_card.us10;
	check(card::blob(v[0], "h", 1, big.data(), 20000), "one waveform");
	std::printf("     %.0f ms on the wire\n", static_cast<double>(g_card.us10 - t2) / 10000.0);
	g_card.in = false;
	check(!card::blob(v[0], "h", 1, big.data(), 20000) && !card::ok(), "a waveform without the card: error");
	g_card.power();
	g_card.in = true;

	g_card.flip_every = 5003;
	check(put(v) && put(v) && file("20261230.CSV") == once + rows + rows + rows + rows,
	      "a wrong bit every 5 KB: found by the checksum, tried again, file right");
	g_card.flip_every = 97;
	check(!put(v) && !card::ok(), "a wrong bit every 100 bytes: error, no wrong data taken as good");
	g_card.flip_every = 0;
	g_card.power();
	check(put(v), "wire good again: works by itself");
	check(fsck(), "fsck.fat finds nothing");

	g_card.slow = 60000;                     /* 192 ms */
	check(put(v), "a slow card");
	g_card.slow = 0;
	g_card.broken = true;
	check(!put(v) && sd::last_error() == sd::Step::kWrite, "the card tells a write error: kWrite");

	g_card = Card{};
	format();
	(void)sh("head -c 41000000 /dev/zero > " + g_dir + "/card_fill; mcopy -i " + g_img + "@@1M " + g_dir
	         + "/card_fill ::FILL 2>&1; mdir -i " + g_img + "@@1M ::");
	load();
	bool full = false;
	std::string want = t19::kHeader;
	for (uint32_t i = 0; i < 300 && !full; i++) {
		full = !put(v);
		want += full ? "" : rows;
	}
	check(full && card::error() == FR_DENIED, "card full: error");
	check(!put(v) && file("20261230.CSV") == want, "and the rows before it stay, none is cut");

	g_card = Card{};
	format();
	std::fill(g_card.mem.begin() + kStart * 512, g_card.mem.begin() + kStart * 512 + 65536, 0);
	check(!card::mount() && card::error() == FR_NO_FILESYSTEM, "no FAT32 on the card: FatFs error 13");
}

}

int main(int argc, char **argv)
{
	g_dir = argc > 1 ? argv[1] : "build";
	g_img = g_dir + "/card.img";
	clock_and_text();
	card_good(false);
	card_good(true);
	card_bad();
	std::puts(g_bad != 0 ? "FAILED" : "all ok");
	return g_bad != 0 ? 1 : 0;
}
