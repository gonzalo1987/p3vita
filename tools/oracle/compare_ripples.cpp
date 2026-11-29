// compare_ripples [--big] [COUNT]: the town view's ripples (p3data/ripples.hpp) on the pseudo-random script of
// re/emu/sesion50/ripples.py (the game's class run in Unicorn), printed as it prints the game's: after each drop,
// step, scroll, clear, size or bend, the counts, the remainders and the hashes of both maps, the blocks and the dead.

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "p3data/ripples.hpp"

using namespace p3::data;

namespace {

struct Lcg {
	uint32_t x = 12345;
	int next() {
		x = x * 1103515245u + 12345u;
		return int((x >> 16) & 0x7FFF);
	}
};

uint32_t fnv(const uint8_t* data, size_t size) {
	uint32_t h = 0x811C9DC5u;
	for (size_t i = 0; i < size; ++i) {
		h = (h ^ data[i]) * 0x01000193u;
	}
	return h;
}

// Each line printed, or (with --check) only hashed.
bool g_print = true;
uint32_t g_hash = 0x811C9DC5u;
void emit(const char* format, ...) __attribute__((format(printf, 1, 2)));
void emit(const char* format, ...) {
	char line[400];
	va_list args;
	va_start(args, format);
	std::vsnprintf(line, sizeof line, format, args);
	va_end(args);
	if (g_print) {
		std::fputs(line, stdout);
	}
	for (const char* c = line; *c; ++c) {
		g_hash = (g_hash ^ uint8_t(*c)) * 0x01000193u;
	}
}

std::string state(const RippleMap& m) {
	std::vector<uint8_t> blocks;
	for (const RippleMap::Block& b : m.blocks()) {
		const uint8_t e[8] = {uint8_t(b.x), uint8_t(uint16_t(b.x) >> 8), uint8_t(b.y), uint8_t(uint16_t(b.y) >> 8),
			uint8_t(b.bit), uint8_t(uint32_t(b.bit) >> 8), uint8_t(uint32_t(b.bit) >> 16), uint8_t(uint32_t(b.bit) >> 24)};
		blocks.insert(blocks.end(), e, e + 8);
	}
	std::vector<uint8_t> dead;
	for (const RippleMap::Block& b : m.dead()) {
		const uint8_t e[4] = {uint8_t(b.x), uint8_t(uint16_t(b.x) >> 8), uint8_t(b.y), uint8_t(uint16_t(b.y) >> 8)};
		dead.insert(dead.end(), e, e + 4);
	}
	char line[200];
	std::snprintf(line, sizeof line, "%zu %zu %d %d %08x %08x %08x %08x", m.blocks().size(), m.dead().size(),
		m.remainder_x(), m.remainder_y(), fnv(m.newest().data(), m.newest().size()),
		fnv(m.older().data(), m.older().size()), fnv(blocks.data(), blocks.size()), fnv(dead.data(), dead.size()));
	return line;
}

// `--big`: ripples.py --big's script, 640 x 480 (4800 blocks, past the lists' 4000): 600 drops, then a step for each
// 20 drops.
int big(int count) {
	RippleMap m;
	Lcg lcg;
	const int w = 640;
	const int h = 480;
	m.resize(w, h);
	emit("size %d %d: %s\n", w, h, state(m).c_str());
	for (int i = 0; i < count; ++i) {
		if (i >= 600 && i % 21 == 0) {
			m.step();
			emit("step: %s\n", state(m).c_str());
		} else {
			const int x = lcg.next() % w;
			const int y = lcg.next() % h;
			m.drop(x, y, 0xFF);
			if (i % 50 == 0) {
				emit("drop %d %d: %s\n", x, y, state(m).c_str());
			}
		}
	}
	return 0;
}

// The game's output's hashes (ripples.py --count 4000, and --count 1501 --big).
constexpr uint32_t kGameSmall = 0xff90e40eu;
constexpr uint32_t kGameBig = 0xedc165ecu;

}  // namespace

int script(int count);

// `--check`: both scripts' output hashed against the game's (FNV-1a of ripples.py's output, 4000 lines of the small
// script and 1501 of the big one, 0 differences on 2026-11-29): ctest's.
int check() {
	g_print = false;
	g_hash = 0x811C9DC5u;
	script(4000);
	const uint32_t small = g_hash;
	g_hash = 0x811C9DC5u;
	big(1501);
	const uint32_t large = g_hash;
	const bool ok = small == kGameSmall && large == kGameBig;
	std::printf("ripples: small %08x (game %08x), big %08x (game %08x): %s\n", small, kGameSmall, large, kGameBig,
		ok ? "equal" : "DIFFERENT");
	return ok ? 0 : 1;
}

int main(int argc, char** argv) {
	if (argc > 1 && std::string(argv[1]) == "--check") {
		return check();
	}
	if (argc > 1 && std::string(argv[1]) == "--big") {
		return big(argc > 2 ? std::atoi(argv[2]) : 2000);
	}
	return script(argc > 1 ? std::atoi(argv[1]) : 2000);
}

int script(int count) {
	static const int kSizes[4][2] = {{96, 64}, {104, 72}, {64, 48}, {120, 80}};
	RippleMap m;
	Lcg lcg;
	int w = kSizes[0][0];
	int h = kSizes[0][1];
	m.resize(w, h);
	emit("size %d %d: %s\n", w, h, state(m).c_str());
	for (int i = 0; i < count; ++i) {
		const int r = lcg.next() % 100;
		if (r < 45) {
			const int x = lcg.next() % (w + 40) - 20;
			const int y = lcg.next() % (h + 40) - 20;
			int v = 0xFF;
			if (lcg.next() % 2 == 0) {
				v = lcg.next() & 0xFF;
			}
			m.drop(x, y, uint8_t(v));
			emit("drop %d %d %d: %s\n", x, y, v, state(m).c_str());
		} else if (r < 85) {
			m.step();
			emit("step: %s\n", state(m).c_str());
		} else if (r < 94) {
			int dx = 0;
			int dy = 0;
			if (lcg.next() % 25 == 0) {
				dx = w + lcg.next() % 30;
				if (lcg.next() % 2 == 0) {
					dx = -dx;
				}
				dy = lcg.next() % 9 - 4;
			} else {
				dx = lcg.next() % 41 - 20;
				dy = lcg.next() % 41 - 20;
			}
			m.scroll(dx, dy);
			emit("scroll %d %d: %s\n", dx, dy, state(m).c_str());
		} else if (r < 96) {
			m.clear();
			emit("clear: %s\n", state(m).c_str());
		} else if (r < 97) {
			const int k = lcg.next() % 4;
			w = kSizes[k][0];
			h = kSizes[k][1];
			m.resize(w, h);
			emit("size %d %d: %s\n", w, h, state(m).c_str());
		} else {
			const int pitch = w * 4 + 16 * (lcg.next() % 3);
			std::vector<uint8_t> surf(size_t(h) * size_t(pitch));
			for (uint8_t& b : surf) {
				b = uint8_t(lcg.next() & 0xFF);
			}
			const int left = lcg.next() % (w / 2);
			const int top = lcg.next() % (h / 2);
			const int right = w - lcg.next() % (w / 2);
			const int bottom = h - lcg.next() % (h / 2);
			m.bend(surf.data(), pitch, 0, 0, left, top, right, bottom);
			emit("bend %d %d %d %d %d: %08x %s\n", pitch, left, top, right, bottom, fnv(surf.data(), surf.size()),
				state(m).c_str());
		}
	}
	return 0;
}
