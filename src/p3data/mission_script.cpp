// The missions' interpreter: 0x4ECF64 (docs/formats/missions.md). Each section of a program is one instruction: its
// first byte the opcode (dispatched by the byte table 0x4F3054 into the jump table 0x4F2E34: 138 with a handler,
// 0x01..0x74 but 0x30 and 0x3D, and 0xE4..0xFB; the rest end the script), then its operands, mostly variables'
// numbers (a byte each) and constants.
//
// Rewritten so far: the loop and its waits (0x00, 0xFD, 0xFE, 0xFF); the variables' and numbers' 0x04..0x07, 0x09,
// 0x0A, 0x21; the arithmetic 0x0B..0x0E; the comparisons 0x17..0x1C, the jump 0x1D; a merchant's rank 0x15; a ship's
// town 0x1E; a ship name 0x20; the humans 0x39; the towns 0x43; an office's town 0x44; a treasure found 0xF0; a
// merchant's names 0x11, 0x12; a town's offices 0x4F; the search of a ship 0x26 / 0x27; an office
// 0x38; the next human 0x3F; a first name 0x23, a family name 0x24; a way between towns 0x53; a wanderer's next town 0x29 (0x533210); a ship by its hull 0x40;
// the mission letter 0xF7; the ware a town lacks 0x2F (0x51BEB0); the sieges' difficulty 0x35; a history event's window
// 0x37 (the interface's); a town besieged 0x45; a sell price 0x4B; the walls' level 0x6B; a siege 0xFA (the operation
// 0x8E); a merchant's money 0xF8; a pirate attack 0xF9, 0xE9, 0xE7 (the operation 0x82); a merchant's ticker line 0xE8;
// a ship's extra loads 0xF1, its [+0x157] 0xF2, its [+0x3F] 0xF3, its cargo 0xF4; the treasure map's letter 0xF6; the
// missions' hold on a ship 0x3A (0x50DF40, 0x50DF70); a ship's sailors 0x3B, owner 0x28, place 0x2A, hull 0x42; a
// mission's pirate sunk 0x51; a merchant's ship with most room in a town 0x6E; a number below 100 0x22; a ship near a
// treasure spot 0x1F; a captain's state 0x2C (0x4D7770); a ship's hull set 0x41; a commission's event 0x46; an
// office's stock 0x47 and its [+0x2E8] 0x48; what wares are worth to the pirates 0x49; a town's or an office's stock
// moved 0x4C, 0xEE; a merchant's float 0x4D; a ship's hold 0x4E; a merchant's letters 0x72 summed 0x50 (0x531260); a
// ship to lead a convoy 0x54; a merchant's [+0x16] 0x61; an event 0xF 0x69; a merchant with an office 0x6A; a ship's
// bit 0x40 0x6C; a merchant's best armed ship 0x6D; a ship's next town 0x6F. The network game's: the leading human
// 0x08, a reputation 0x2E, a merchant's ship by chance 0x36, a ship's cargo 0x3E, the Hanse's town 0x56, a merchant's
// ship by speed 0x57 or by a ware 0x5A, the variables by number 0x58 and 0x59, a ship's sailors 0xEB. The campaigns':
// a merchant's money 0x01, [+0x46C] 0x2D, [+0x17] 0x31; his ships of a type 0x03, to lead a convoy 0x33, with most room
// 0x2B, by chance 0x70, not waiting 0x72; a town's residents 0x34, mayor 0x60, stock 0x62, [+0x300] 0xE6; the nearest
// town by sea 0x5B (0x448610); the chronicle searched 0x5C; a ship sold 0x5D (0x509250); an office's buildings counted
// 0x5E, sold 0x5F (0x5256F0), put on sale 0x63 (0x28); the AI's ships marked 0x64; a town by its file name 0x65
// (0x5136A0); a pirate's ship 0x66; a ship given 0x67 (0x50E000); fires 0xE5, 0xED (0x7D, 0x525B90); a plague 0xEC
// (0x7C); an event 9 0xFB; a window 0xEF. The ones no file uses: days since the start 0x02, the pirates' ships 0x0F,
// a ship above the mean firepower 0x10 (0x515750), a merchant's sex 0x13 and title 0x14, an event's [+0x8] 0x16, a
// treasure map's letter 0x25 (0x4D7720), a docked ship out of some towns 0x32, a table of keys and times 0x3C, a
// tavern's mission letter 0x4A (0x4D7900), a week's use of a ware 0x52, the best armed ship 0x55, a letter 0x22 0x68,
// the towns with a speciality 0x71, a merchant's [+0x31] 0x73, a ship with room 0x74, the specialities again 0xE4
// (0x4DC800), a ship sunk 0xEA, a message window 0xF5. The handlers came in parts, in the order the saves run them
// (re/emu/sesion47/opcount.sh), all 138 by 2026-11-20; an instruction without a handler ends the script as an unknown
// one does, and is counted (unwritten_mission_ops).

#include "p3data/mission_script.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "p3data/game_fixes.hpp"
#include "p3data/game_memory.hpp"
#include "p3data/letters.hpp"
#include "p3data/mail.hpp"
#include "p3data/missions.hpp"
#include "p3data/sailing.hpp"
#include "p3data/savegame.hpp"
#include "p3data/tavern_window.hpp"
#include "p3data/trade.hpp"
#include "p3data/town_tick/internal.hpp"

namespace p3::data::missions_detail {

namespace {

uint32_t g_unwritten[256];

// The instructions with a handler of their own in the game (0x4F3054 → 0x4F2E34 not its default 0x4F2D44).
bool has_handler(uint8_t op) {
	return (op >= 0x01 && op <= 0x74 && op != 0x30 && op != 0x3D) || (op >= 0xE4 && op <= 0xFB);
}

// A running script: its event, program and variables (the game's esi, [esi+0x8], [esi+0xC]).
struct Run {
	SaveGame& save;
	uint16_t event;
	// The event, by its index each time: an instruction that makes an event (0x46) may move the array (0x4D8CF0 grows
	// it), as the game reads the event again after it.
	GameMemory<0x18>& e() const { return save.events[event]; }
	const std::vector<uint8_t>& p;
	std::vector<uint32_t>& vars;

	// The current section's offset ([+0x14]) and its bytes.
	uint32_t at() const {
		const size_t o = 4 + 4 * size_t(e().u16(0x14));
		uint32_t v = 0;
		if (o + 4 <= p.size()) {
			std::memcpy(&v, p.data() + o, 4);
		}
		return v;
	}
	uint8_t b(uint32_t k) const {
		const size_t o = size_t(at()) + k;
		return o < p.size() ? p[o] : 0;
	}
	uint16_t w(uint32_t k) const { return uint16_t(b(k) | b(k + 1) << 8); }
	// A jump: [+0x14] the section of the u16 at the byte `k` (the loop doesn't move it on: 0x4F2C97).
	void jump(uint32_t k) { e().u16(0x14) = w(k); }
	uint32_t d(uint32_t k) const { return uint32_t(w(k)) | uint32_t(w(k + 2)) << 16; }
	// The program's string at the offset of the u32 at the byte `k` (empty past the program).
	std::string text(uint32_t k) const {
		std::string out;
		for (size_t o = d(k); o < p.size() && p[o] != 0; ++o) {
			out += char(p[o]);
		}
		return out;
	}
	// A variable by the operand byte `k` (the game indexes the buffer without a check).
	uint32_t& var(uint32_t k) {
		static uint32_t outside = 0;
		const uint8_t v = b(k);
		if (v < vars.size()) {
			return vars[v];
		}
		outside = 0;
		return outside;
	}
};

// The script ends: its program let go (0x4F37E0) and its variables freed ([+0xC] to 0).
void end_script(SaveGame& save, uint16_t event, MissionData::Script& script) {
	fn_4f37e0(save, script.program);
	script.variables.clear();
	save.events[event].u32(0xC) = 0;
}

// 0x533210 (on the world): the town nearest to `town` by the world's matrix (town_travel: [k · n + town], k's way to
// it), not `town` itself nor one of `avoid`, nor, for a ship (below the ships' count) of a type ([+0xE]) above 1, a
// town with the bit 1 of its [+0x2C8]; 0 if none. With `wander`, then the first town within the best way + 2 (the
// same ones left out) whose turn comes: the world's tick, counted up for each such town, a multiple of 3.
uint8_t fn_533210(const SaveGame& save, uint32_t town, const uint32_t* avoid, int32_t count, bool wander, uint32_t ship) {
	const GlobalMemory& g = save.globals;
	const uint32_t n = g.u32(global::kWorldTownCount);
	const bool has_ship = uint16_t(ship) != 0xFFFF && uint16_t(ship) < g.u16(global::kShipCount) &&
		uint16_t(ship) < save.ships.size();
	const uint8_t type = has_ship ? save.ships[uint16_t(ship)].memory.u8(0xE) : 0;
	auto left_out = [&](uint32_t k) {
		if (has_ship && k < save.towns.size() && (save.towns[k].memory.u8(0x2C8) & 1) && type > 1) {
			return true;
		}
		for (int32_t i = 0; i < count; ++i) {
			if (avoid[i] == k) {
				return true;
			}
		}
		return false;
	};
	auto way = [&](uint32_t k) -> uint32_t {
		const size_t at = size_t(k) * n + town;
		return at < save.town_travel.size() ? save.town_travel[at] : 0;
	};
	uint32_t best = 0x0FFFFFFF;
	uint32_t found = 0;
	for (uint32_t k = 0; k < n; ++k) {
		if (k == town || way(k) >= best || left_out(k)) {
			continue;
		}
		found = k;
		best = way(k);
	}
	if (wander) {
		uint32_t turn = g.u32(global::kWorldTick);
		for (uint32_t k = 0; k < n; ++k) {
			if (k == town || way(k) >= best + 2) {
				continue;
			}
			if (turn++ % 3 != 0 || left_out(k)) {
				continue;
			}
			return uint8_t(k);
		}
	}
	return uint8_t(found);
}

// 0x51BEB0 (on the town): the ware it lacks the most: of the wares 0..19 but 6 (spices), those whose u16 [+0x844 + 16 ·
// the ware] isn't 0 and whose stock ([+0x4 + 4 · ware], signed) is below its [+0x4F4 + 16 · ware], the one with the
// lowest stock / [+0x4F0 + 16 · ware] (floats) below 400; 0x1F if none. The u16 is the workers of the town's facility
// [+0x840 + 16 · k] of the business type k numbered as the ware: the game reads the ware's business type (0x672C88)
// and leaves it unused, its branch for the whale oil (0xFF, with [+0x2CC] above 1000) under a check of the ware's
// number against 0x15 that is always true; the market hall's 0x5DE3xx reads the facility of the ware's type.
// GAME BUG (0x51BEE1 compares the ware's number where it means its type): fixed behind fix_game_bugs at the user's word
// (21-11-2026): the facility of the ware's business type, the whale oil's (0xFF) by the town's [+0x2CC] above 1000.
uint8_t fn_51beb0(const SavedTown& st) {
	// 0x672C88: the business type making each ware (0xFF the whale oil).
	static constexpr uint8_t kWareBusiness[20] = {0x09, 0x0A, 0x05, 0x06, 0x0D, 0x08, 0x00, 0x10, 0x0C, 0x04, 0xFF, 0x0B,
		0x07, 0x0A, 0x0F, 0x13, 0x0E, 0x14, 0x11, 0x12};
	const TownMemory& t = st.memory;
	float best = 400.0f;
	uint8_t found = 0x1F;
	for (uint32_t ware = 0; ware < 20; ++ware) {
		if (ware == 6) {
			continue;
		}
		const uint8_t type = kWareBusiness[ware];
		if (fix_game_bugs()) {
			if (type < 0x15 ? t.u16(0x844 + 16 * uint32_t(type)) == 0 : type != 0xFF || t.u32(0x2CC) <= 1000) {
				continue;
			}
		} else if (t.u16(0x844 + 16 * ware) == 0) {
			continue;
		}
		const int32_t stock = t.s32(4 + 4 * ware);
		if (stock >= t.s32(0x4F4 + 16 * ware)) {
			continue;
		}
		const int32_t by = t.s32(0x4F0 + 16 * ware);
		float ratio;
		if (by != 0) {
			ratio = float(stock) / float(by);
		} else if (stock == 0) {
			continue;  // (0 / 0: the x87's NaN, never below.)
		} else {
			ratio = stock > 0 ? HUGE_VALF : -HUGE_VALF;  // (The x87's infinities.)
		}
		if (ratio < best) {
			best = ratio;
			found = uint8_t(ware);
		}
	}
	return found;
}

// 0x50DF40 and 0x50DF70 (on the ships' object, a ship below the count): the missions' hold on a ship ([+0x137], a
// sunk or deleted ship with it waits in the list [+0xE6] instead of the free list [+0xE2]: Sailing's free) one up (up
// to 0xFA) or one down (from 0); going down, the waiting ships whose count is 0 go from [+0xE6] (next [+0x6]) to the
// head of [+0xE2].
void fn_50df40(SaveGame& s, uint16_t ship) {
	if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size() && s.ships[ship].memory.u8(0x137) < 0xFA) {
		++s.ships[ship].memory.u8(0x137);
	}
}

void fn_50df70(SaveGame& s, uint16_t ship) {
	GlobalMemory& g = s.globals;
	const uint16_t count = g.u16(global::kShipCount);
	if (ship >= count || ship >= s.ships.size()) {
		return;
	}
	if (s.ships[ship].memory.u8(0x137) != 0) {
		--s.ships[ship].memory.u8(0x137);
	}
	uint16_t* link = &g.u16(global::kShips + 0xE6);
	for (uint32_t guard = 0; *link < count && *link < s.ships.size() && guard < 0x10000; ++guard) {
		const uint16_t i = *link;
		ShipMemory& m = s.ships[i].memory;
		if (m.u8(0x137) == 0) {
			*link = m.u16(0x6);
			m.u16(0x6) = g.u16(global::kShips + 0xE2);
			g.u16(global::kShips + 0xE2) = i;
		} else {
			link = &m.u16(0x6);
		}
	}
}

// 0x531260 (on the world): a date's tick: (year · 365 + the days before the month (0x672D78) + the day − 1, the day
// cut to the month's length (0x672D94); a month past 11: the next year's start) · 256.
uint32_t fn_531260(uint8_t day, uint8_t month, uint16_t year) {
	static constexpr uint16_t kBefore[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
	static constexpr uint16_t kLength[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	uint32_t days = uint32_t(year) * 365;
	if (month > 11) {
		return (days + 365) << 8;
	}
	days += kBefore[month];
	if (day > 1) {
		days += (day > kLength[month] ? kLength[month] : day) - 1u;
	}
	return days << 8;
}

// 0x4C and 0xEE: `units` loads (· 2000; · 200 for a ware in barrels, 0x672C14) of the ware into a stock (a negative
// count takes them out, at most what there is); returns what moved in loads or barrels (signed).
int32_t move_stock(int32_t& stock, uint32_t ware, uint32_t units) {
	static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
	const int32_t unit = kBarrels[ware] ? 200 : 2000;
	const int32_t amount = int32_t(units * uint32_t(unit));
	int32_t moved = amount;
	if (amount < 0) {
		const int32_t out = int32_t(0u - uint32_t(amount));
		if (stock < out) {
			moved = stock;
			stock = 0;
		} else {
			moved = out;
			stock = int32_t(uint32_t(stock) + uint32_t(amount));
		}
	} else {
		stock = int32_t(uint32_t(stock) + uint32_t(amount));
	}
	return moved / unit;
}

// 0x525B90 (on the town; the instructions 0xE5 and 0xED): where a fire breaks out. A count n — key modulo the town's
// records ([+0x776]) or, for a key of −1, its [+0x31C] & 0x3F (0x7F from 0x80 records on) — of the buildings that burn
// (0x672B3C by type: houses and businesses, 0x29, 0x2C) through the town's list [+0x764], then its offices' (from its
// [+0x784] by [+0x2CA]) businesses [+0x2CE], then their houses [+0x2D0] (by the records' [+0x4]): the n-th one's x and y
// (the last met when the lists end first), 0xFF and 0xFF if none or n is 0. (No records with a key: the game divides
// by 0.)
void fn_525b90(const SaveGame& s, uint32_t town, uint8_t& x, uint8_t& y, uint32_t key) {
	static constexpr uint8_t kFlammable[0x39] = {0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
		1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
	x = 0xFF;
	y = 0xFF;
	if (town >= s.towns.size()) {
		return;
	}
	const SavedTown& st = s.towns[town];
	const TownMemory& t = st.memory;
	const uint32_t records = t.u16(0x776);
	uint32_t n = t.u32(0x31C);
	if (key != 0xFFFFFFFFu) {
		n = records ? key % records : 0;
	} else {
		n &= records < 0x80 ? 0x3Fu : 0x7Fu;
	}
	uint32_t rec = t.u16(0x764);
	uint32_t office = t.u16(0x784);
	bool businesses = true;
	for (uint32_t guard = 0; n > 0 && guard < 0x100000; ++guard) {
		if (rec < records) {
			if (rec >= st.records.size()) {
				return;
			}
			const BuildingRecord& r = st.records[rec];
			rec = r.next;
			if (r.type < sizeof kFlammable && kFlammable[r.type]) {
				x = r.x;
				--n;
				y = r.y;
			}
		} else if (office < s.globals.u16(global::kWorldOfficeCount) && office < s.offices.size()) {
			const OfficeMemory& o = s.offices[office].memory;
			office = o.u16(0x2CA);
			rec = businesses ? o.u16(0x2CE) : o.u16(0x2D0);
		} else {
			if (!businesses) {
				return;
			}
			businesses = false;
			office = t.u16(0x784);
		}
	}
}

// 0xE5 and 0xED: the operation 0x7D (a fire in the town, 0x5366A0) for the town `town` with the byte `marked` in its
// [+0xE]: [+0x4] now + 10, [+0x8] 0, [+0xA] the town's residents / 300 (/ 800 when its [+0x789] · 5000 isn't below
// residents · 8), [+0xC] and [+0xD] the site of 0x525B90 with `key`; queued when there is one.
void queue_fire(SaveGame& s, uint32_t town, uint8_t marked, uint32_t key) {
	if (town >= s.towns.size()) {
		return;
	}
	const TownMemory& t = s.towns[town].memory;
	const int32_t residents = t.s32(0x2D4);
	const int32_t share = int32_t(uint32_t(t.u8(0x789)) * 5000u) < int32_t(uint32_t(residents) * 8u) ? residents / 300
																										: residents / 800;
	uint8_t op[0x14] = {};
	const uint32_t when = s.globals.u32(global::kWorldTick) + 10;
	std::memcpy(op + 4, &when, 4);
	const uint16_t part = uint16_t(share);
	std::memcpy(op + 0xA, &part, 2);
	op[0xE] = marked;
	fn_525b90(s, town, op[0xC], op[0xD], key);
	if (op[0xC] != 0xFF) {
		op[0] = 0x7D;
		tick::enqueue_operation(s, op, sizeof(op));
	}
}

// What an instruction leaves: the script ends there (an unknown instruction, 0x4F2D44: the program let go and the
// variables freed by the caller), it goes on at the next section (0x4F2C93), or it jumped (0x4F2C97).
enum class Step { End, Next, Jumped };

// One instruction (the jump table's handlers).
Step step(Run& r, uint8_t op) {
	switch (op) {
	case 0x04: {
		// 0x4EEB62: v ← a human merchant (kind 0) of the game's choosing: the town (v modulo the towns' count)'s
		// [+0x2D4] modulo how many humans there are (signed, kept as a byte) is the rank of the one taken, counting
		// the humans from the merchant 0; the merchants' count if no rank matches (a negative remainder). (No human:
		// the game divides by 0.)
		SaveGame& s = r.save;
		const uint16_t merchants = s.globals.u16(global::kWorldMerchantCount);
		auto human = [&](uint32_t m) { return m < s.merchants.size() && s.merchants[m].kind() == 0; };
		int8_t humans = 0;
		for (uint32_t m = 0; m < merchants; ++m) {
			humans = int8_t(humans + (human(m) ? 1 : 0));
		}
		const uint32_t towns = s.globals.u32(global::kWorldTownCount);
		const uint32_t town = towns ? r.var(1) % towns : 0;
		const int32_t field = town < s.towns.size() ? s.towns[town].memory.s32(0x2D4) : 0;
		const uint8_t rank = humans ? uint8_t(field % humans) : 0;
		int8_t seen = -1;
		uint32_t m = 0;
		for (; m < merchants; ++m) {
			seen = int8_t(seen + (human(m) ? 1 : 0));
			if (int32_t(seen) == int32_t(rank)) {
				break;
			}
		}
		r.var(1) = m;
		return Step::Next;
	}
	case 0x05:  // 0x4EEC39: v ← now (@fn 0x4F3860 on the world: [0x6DE4B4]).
		r.var(1) = r.save.globals.u32(global::kWorldTick);
		return Step::Next;
	case 0x06:  // 0x4EECE2: b ← now + a days (a · 256 ticks).
		r.var(2) = r.save.globals.u32(global::kWorldTick) + (r.var(1) << 8);
		return Step::Next;
	case 0x07: {  // 0x4EED2D: b ← the merchant a's home town ([+0x19]).
		const uint32_t m = r.var(1);
		r.var(2) = m < r.save.merchants.size() ? r.save.merchants[m].memory.u8(0x19) : 0;
		return Step::Next;
	}
	case 0x09: {
		// 0x4EEDFD: b ← a number below a of the game's own: now, plus the ship of the ships' object's [+0xEA]
		// (@fn 0x4F38A0) [+0x1C] and [+0x20] when it is below the ships' count, plus the event list's [+0x8]; its
		// remainder by a (signed). (a 0: the game divides by 0.)
		SaveGame& s = r.save;
		uint32_t n = s.globals.u32(global::kWorldTick);
		const uint16_t ship = s.globals.u16(global::kShips + 0xEA);
		if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size()) {
			n += s.ships[ship].memory.u32(0x1C);
			n += s.ships[ship].memory.u32(0x20);
		}
		n += s.globals.u16(0x6DD744);
		const int32_t by = int32_t(r.var(1));
		r.var(2) = by != 0 && !(by == -1 && int32_t(n) == INT32_MIN) ? uint32_t(int32_t(n) % by) : 0;
		return Step::Next;
	}
	// The arithmetic of two variables a and b into c (32 bits; the quotient signed, its remainder dropped).
	case 0x0B:  // 0x4EEED1
		r.var(3) = r.var(1) + r.var(2);
		return Step::Next;
	case 0x0C:  // 0x4EEEF3
		r.var(3) = r.var(1) - r.var(2);
		return Step::Next;
	case 0x0D:  // 0x4EEF15
		r.var(3) = r.var(1) * r.var(2);
		return Step::Next;
	case 0x0E: {  // 0x4EEF36 (b 0: the game divides by 0)
		const int32_t a = int32_t(r.var(1));
		const int32_t b = int32_t(r.var(2));
		r.var(3) = b != 0 && !(b == -1 && a == INT32_MIN) ? uint32_t(a / b) : 0;
		return Step::Next;
	}
	case 0x0A:  // 0x4EEEAA: v ← the u32 at the byte 2.
		r.var(1) = r.d(2);
		return Step::Next;
	// The comparisons of two variables (signed): true → the section of the u16 at the byte 3, else at 5.
	case 0x17:  // 0x4EF2DF: a < b.
		r.jump(int32_t(r.var(1)) < int32_t(r.var(2)) ? 3 : 5);
		return Step::Jumped;
	case 0x18:  // 0x4EF30B: a <= b.
		r.jump(int32_t(r.var(1)) <= int32_t(r.var(2)) ? 3 : 5);
		return Step::Jumped;
	case 0x19:  // 0x4EF337: a == b.
		r.jump(r.var(1) == r.var(2) ? 3 : 5);
		return Step::Jumped;
	case 0x1A:  // 0x4EF35F: a != b.
		r.jump(r.var(1) != r.var(2) ? 3 : 5);
		return Step::Jumped;
	case 0x1B:  // 0x4EF387: a >= b.
		r.jump(int32_t(r.var(1)) >= int32_t(r.var(2)) ? 3 : 5);
		return Step::Jumped;
	case 0x1C:  // 0x4EF3B3: a > b.
		r.jump(int32_t(r.var(1)) > int32_t(r.var(2)) ? 3 : 5);
		return Step::Jumped;
	case 0x21: {
		// 0x4EF4B6: v ← a number of the game's own: (now + the event list's [+0x8] (u16 0x6DD744) + the u32 at the
		// towns' array + 0xCCC (the town 1's [+0x2D4]) ) · the section, modulo the towns' count (0x4F3680:
		// [0x6DE4B0]), unsigned.
		const SaveGame& s = r.save;
		const uint32_t mixed = (s.globals.u32(global::kWorldTick) + s.globals.u16(0x6DD744) +
								   (s.towns.size() > 1 ? s.towns[1].memory.u32(0x2D4) : 0)) *
			uint32_t(r.e().u16(0x14));
		const uint32_t towns = s.globals.u32(global::kWorldTownCount);
		r.var(1) = towns ? mixed % towns : 0;  // (The game divides by 0 without towns: never.)
		return Step::Next;
	}
	case 0xF7: {
		// 0x4ED4A0: a mission letter. Its type b1 + 0x3C (0x71 past 0x40), its [+0x5] the variable b2's low byte;
		// its record [+0x4] the variable b4, [+0x8] the event being run (the event list's [+0x8], 0x6DD744), [+0xA]
		// b3 (the first variable for the answer), [+0xB] b6 (how many answers), [+0xC] b5, [+0xD] 0xFF, [+0xE] and
		// [+0xF] 0, [+0x0] the buffer's bytes; its text from the program at the u32 of the byte 8
		// (mission_letter_text). With answers, b1 not 5 and an addressee (the variable b5) below 0: the variables
		// b3..b3+7 get b6, b5..b5+7 −1 (a memset of 0x20 bytes), then, as b5 is −1 now, each human merchant k his own
		// copy, the variable b5 + k his index and the record's [+0xA] one more after each (the game's branch for −3,
		// the owners of the offices of the town [+0x5], comes after the memset: it can't be taken). Otherwise the
		// variable b3 gets b6 and the letter goes to the variable b5 (0x4D6530). With b7, the ticker line 0x12 for
		// b5 with b2 (0x548CA0; the player's messages window told, 0x47D1F0: the interface's).
		SaveGame& s = r.save;
		const uint8_t b1 = r.b(1);
		const uint8_t b3 = r.b(3);
		const uint8_t b5 = r.b(5);
		const uint8_t answers = r.b(6);
		uint8_t type = uint8_t(b1 + 0x3C);
		if (type > 0x40) {
			type = 0x71;
		}
		Letter letter(type);
		letter.entry.u8(5) = uint8_t(r.var(2));
		GameMemory<0x10> record{};
		record.u32(4) = r.var(4);
		record.u16(8) = s.globals.u16(0x6DD744);
		record.u8(0xA) = b3;
		record.u8(0xB) = answers;
		record.u8(0xC) = b5;
		record.u8(0xD) = 0xFF;
		const Sailing* sailing = tick::event_sailing();
		letter.buffer = mission_letter_text(s, sailing ? sailing->texts() : nullptr, r.p, r.d(8), r.vars, answers, record);
		record.u32(0) = uint32_t(letter.buffer.size());
		if (std::getenv("P3_MISSION_TRACE")) {  // (The tools' trace: the letter's text, its NULs as «|».)
			std::string shown;
			for (const uint8_t c : letter.buffer) {
				shown += c == 0 ? '|' : char(c);
			}
			std::fprintf(stderr, "letter %s\n", shown.c_str());
		}
		letter.record = record;
		auto at = [&](uint32_t index) -> uint32_t* { return index < r.vars.size() ? &r.vars[index] : nullptr; };
		if (answers != 0 && b1 != 5 && int32_t(r.var(5)) < 0) {
			// GAME BUG (0x4EDD3B): the addressee looked at after the memset, always −1. Fixed behind fix_game_bugs (the
			// user's word, 21-11-2026): the one before it, −3 the owners of the offices of the letter's town (0x4EDD57:
			// from its [+0x784] by their [+0x2CA], each human owner his copy and his index in the variable b5 + k),
			// −1 every human, another nobody.
			const int32_t addressee = fix_game_bugs() ? int32_t(r.var(5)) : -1;
			for (uint32_t k = 0; k < 8; ++k) {
				if (uint32_t* v = at(b3 + k)) {
					*v = answers;
				}
			}
			for (uint32_t k = 0; k < 8; ++k) {
				if (uint32_t* v = at(b5 + k)) {
					*v = 0xFFFFFFFFu;
				}
			}
			uint32_t k = 0;
			auto tell = [&](uint16_t m) {
				if (uint32_t* v = at(b5 + k)) {
					*v = m;
				}
				++k;
				send_letter(s, m, letter);
				letter.record->u8(0xA) = uint8_t(letter.record->u8(0xA) + 1);
			};
			if (addressee == -3) {
				const uint8_t town = letter.entry.u8(5);
				const uint16_t offices = s.globals.u16(0x6DE4A8);
				for (uint16_t o = town < s.towns.size() ? s.towns[town].memory.u16(0x784) : 0xFFFF;
					 o < offices && o < s.offices.size(); o = s.offices[o].memory.u16(0x2CA)) {
					const uint16_t owner = s.offices[o].memory.u16(0x2C4);
					if (owner < s.merchants.size() && s.merchants[owner].kind() == 0) {
						tell(owner);
					}
				}
			} else if (addressee == -1) {
				for (uint16_t m = 0; m < s.globals.u16(global::kWorldMerchantCount); ++m) {
					if (m < s.merchants.size() && s.merchants[m].kind() == 0) {
						tell(m);
					}
				}
			}
		} else {
			if (uint32_t* v = at(b3)) {
				*v = answers;
			}
			send_letter(s, int32_t(r.var(5)), letter);
		}
		if (r.b(7) != 0) {
			send_ticker(s, uint16_t(r.var(5)), 0x12, uint16_t(r.var(2)));
		}
		return Step::Next;
	}
	case 0x1D:  // 0x4EF3DF: on at the section of the u16 at the byte 1.
		r.jump(1);
		return Step::Jumped;
	case 0x1E: {
		// 0x4EF3F0: b ← −1, then, for a ship a below the ships' count (signed) in a state below 0xF but 2 and 3, its
		// town ([+0x39]).
		const SaveGame& s = r.save;
		const int32_t ship = int32_t(r.var(1));
		r.var(2) = 0xFFFFFFFFu;
		if (ship < int32_t(s.globals.u16(global::kShipCount)) && ship >= 0 && size_t(ship) < s.ships.size()) {
			const uint16_t state = s.ships[size_t(ship)].memory.u16(0x134);
			if (state < 0xF && state != 2 && state != 3) {
				r.var(2) = s.ships[size_t(ship)].memory.u8(0x39);
			}
		}
		return Step::Next;
	}
	case 0x15: {  // 0x4EF260: b ← the merchant a's rank in his home town (@fn 0x4F3760: [+0x39C + [+0x19]]).
		const uint32_t m = r.var(1);
		r.var(2) = m < r.save.merchants.size()
			? r.save.merchants[m].memory.u8(0x39C + r.save.merchants[m].memory.u8(0x19))
			: 0;
		return Step::Next;
	}
	case 0x20: {
		// 0x4EF485: v ← the next ship name's number (@fn 0x50DF00 on the ships' object, as 0x509A50 names a ship:
		// [+0xEE] + [+0xF0] modulo 307 into [+0xEE] until below the names' count, 0x6DDB78).
		GlobalMemory& g = r.save.globals;
		const uint16_t names = g.u16(0x6DDB78);
		uint16_t name = g.u16(global::kShips + 0xEE);
		if (names != 0) {  // (None: the game loops.)
			const uint16_t step = g.u16(global::kShips + 0xF0);
			do {
				name = uint16_t(int32_t(uint16_t(g.u16(global::kShips + 0xEE) + step)) % 0x133);
				g.u16(global::kShips + 0xEE) = name;
			} while (name >= names);
		}
		r.var(1) = name;
		return Step::Next;
	}
	case 0x11:  // 0x4EF112: b ← the merchant a's family name ([+0x1D]).
	case 0x12: {  // 0x4EF161: b ← his first name ([+0x1C]).
		const uint32_t m = r.var(1);
		r.var(2) = m < r.save.merchants.size() ? r.save.merchants[m].memory.u8(op == 0x11 ? 0x1D : 0x1C) : 0;
		return Step::Next;
	}
	case 0x4F: {
		// 0x4F1B74: c ← how many offices the town b has (from its [+0x784] by [+0x2CA], below the offices' count) by
		// the mode a: 0 a human's (its owner [+0x2C4] of kind 0), 1 the others', 2 all; another none.
		const SaveGame& s = r.save;
		const uint32_t mode = r.var(1);
		const uint32_t town = r.var(2);
		r.var(3) = 0;
		const uint16_t offices = s.globals.u16(global::kWorldOfficeCount);
		uint16_t i = town < s.towns.size() ? s.towns[town].memory.u16(0x784) : 0xFFFF;
		for (; i < offices && i < s.offices.size(); i = s.offices[i].memory.u16(0x2CA)) {
			const uint16_t owner = s.offices[i].memory.u16(0x2C4);
			const bool human = owner < s.merchants.size() && s.merchants[owner].kind() == 0;
			if ((mode == 0 && human) || (mode == 1 && !human) || mode == 2) {
				++r.var(3);
			}
		}
		return Step::Next;
	}
	case 0x39: {  // 0x4F0F6A: v ← how many human merchants (kind 0) there are.
		const SaveGame& s = r.save;
		uint32_t humans = 0;
		for (uint32_t m = 0; m < s.globals.u16(global::kWorldMerchantCount); ++m) {
			humans += m < s.merchants.size() && s.merchants[m].kind() == 0 ? 1 : 0;
		}
		r.var(1) = humans;
		return Step::Next;
	}
	case 0x43:  // 0x4F1592: v ← the towns' count (@fn 0x4F3680: [0x6DE4B0]).
		r.var(1) = r.save.globals.u32(global::kWorldTownCount);
		return Step::Next;
	case 0x44: {
		// 0x4F15AC: b ← the town ([+0x2C6]) of one of the merchant a's offices (from his [+0xC] by [+0x2C8], below the
		// offices' count): the one now modulo how many he has (unsigned) steps from the first. (None: the game
		// divides by 0.)
		const SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		const uint16_t offices = s.globals.u16(global::kWorldOfficeCount);
		auto next = [&](uint16_t i) { return i < s.offices.size() ? s.offices[i].memory.u16(0x2C8) : uint16_t(0xFFFF); };
		const uint16_t first = who < s.merchants.size() ? s.merchants[who].memory.u16(0xC) : 0xFFFF;
		uint32_t count = 0;
		for (uint16_t i = first; i < offices && count < 0x10000; i = next(i)) {
			++count;
		}
		if (count == 0) {
			return Step::Next;
		}
		uint16_t at = first;
		for (uint32_t k = s.globals.u32(global::kWorldTick) % count; k > 0; --k) {
			at = next(at);
		}
		r.var(2) = at < s.offices.size() ? s.offices[at].memory.u8(0x2C6) : 0;
		return Step::Next;
	}
	case 0xF0:  // 0x4EE238: the treasure spot b found by the merchant a (0x4D7030 on the mailbox: his map letters).
		treasure_found(r.save, r.var(1), r.var(2));
		return Step::Next;
	case 0x23: {
		// 0x4EF588: b ← a first name's number of the game's own: (now + the event list's [+0x8]) · the town 7's
		// [+0x348] (the towns' array + 0x4910), its high byte cleared; then by the variable a, 1 a man's (modulo the
		// men's names' count, the names object's [+0xD0]), 2 a woman's (modulo the women's, [+0xD2], with the bit
		// 0x80: the women's list), another by its bit 0x80 (set: a woman's).
		const SaveGame& s = r.save;
		uint32_t n = s.globals.u32(global::kWorldTick) + s.globals.u16(0x6DD744);
		n *= s.towns.size() > 7 ? s.towns[7].memory.u32(0x348) : 0;
		n &= 0x00FFFFFF;
		const uint32_t mode = r.var(1);
		const bool man = mode == 1 || (mode != 2 && !(mode & 0x80));
		// The first names' counts of the names object 0x6DDAA0: a man's [+0xD0] (@fn 0x4F38D0), a woman's [+0xD2]
		// (@fn 0x4F38E0).
		const uint16_t names = s.globals.u16(man ? 0x6DDB70 : 0x6DDB72);
		n = names ? n % names : 0;  // (None: the game divides by 0.)
		r.var(2) = man ? n : n | 0x80;
		return Step::Next;
	}
	case 0x53:  // 0x4EFB40: c ← the way from the town a to the town b (0x531B70: the world's matrix; 0xFF outside it).
		r.var(3) = tick::ship_trade_detail::fn_531b70(r.save, r.var(1), r.var(2));
		return Step::Next;
	case 0x24: {
		// 0x4EF65F: v ← a family name's number of the game's own: (the event list's [+0x8] (0x6DD744) + the u32 at
		// the towns' array + 0x3EEC (the town 6's [+0x31C]) + the one at + 0x4910 (the town 7's [+0x348])) · now's
		// low 16 bits, its low 28 bits, modulo the families' count (the names object's [+0xD4], @fn 0x4F38F0).
		const SaveGame& s = r.save;
		uint32_t n = s.globals.u16(0x6DD744);
		n += s.towns.size() > 6 ? s.towns[6].memory.u32(0x31C) : 0;
		n += s.towns.size() > 7 ? s.towns[7].memory.u32(0x348) : 0;
		n *= s.globals.u32(global::kWorldTick) & 0xFFFF;
		n &= 0x0FFFFFFF;
		const uint16_t families = s.globals.u16(0x6DDB74);
		r.var(1) = families ? n % families : 0;  // (None: the game divides by 0.)
		return Step::Next;
	}
	case 0x29: {
		// 0x4EFBAA: the town after d for a wanderer that was in a, b and c (0x533210 on d, those three left out,
		// wandering by the variable e, no ship); then a ← b, b ← c, c ← d and d ← it.
		const uint32_t seen[3] = {r.var(1), r.var(2), r.var(3)};
		const uint8_t next = fn_533210(r.save, r.var(4), seen, 3, r.var(5) != 0, 0xFFFF);
		r.var(1) = r.var(2);
		r.var(2) = r.var(3);
		r.var(3) = r.var(4);
		r.var(4) = next;
		return Step::Next;
	}
	case 0x40: {
		// 0x4F12BB: f ← −1, then the first ship of the merchant c (from his [+0xE] by [+0x4], below the ships' count)
		// whose hull ([+0x18] · 100 / [+0x14], signed) is at least b with the variable a set, below b without it, and
		// whose state ([+0x134]) the mode d takes: 0 the state 0xF, 1 below 4, 2 and over either; another mode none.
		SaveGame& s = r.save;
		const bool above = r.var(1) != 0;
		const int32_t hull = int32_t(r.var(2));
		const uint32_t who = r.var(3);
		const int32_t mode = int32_t(r.var(4));
		r.var(5) = 0xFFFFFFFFu;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			const int32_t max = m.s32(0x14);
			const int32_t percent = max ? m.s32(0x18) * 100 / max : 0;  // (A max of 0: the game divides by 0.)
			if (above ? percent < hull : percent >= hull) {
				continue;
			}
			const uint16_t state = m.u16(0x134);
			const bool taken = mode >= 2 ? (state == 0xF || state < 4) : mode == 0 ? state == 0xF : mode == 1 && state < 4;
			if (taken) {
				r.var(5) = id;
				break;
			}
		}
		return Step::Next;
	}
	case 0x3F: {
		// 0x4F1253: b ← the next human merchant (kind 0) after a, round from the last to the merchant 0 (signed,
		// below the merchants' count); a itself when there is no other. (A −1 with no human: the game loops.)
		SaveGame& s = r.save;
		const int32_t from = int32_t(r.var(1));
		r.var(2) = uint32_t(from);
		const int32_t merchants = s.globals.u16(global::kWorldMerchantCount);
		int32_t m = from + 1;
		for (uint32_t guard = 0; m != from && guard < 0x10000; ++guard) {
			if (m >= merchants) {
				m = 0;
			}
			if (size_t(m) < s.merchants.size() && s.merchants[size_t(m)].kind() == 0) {
				r.var(2) = uint32_t(m);
				break;
			}
			++m;
		}
		return Step::Next;
	}
	case 0x38:
		// 0x4F0EFA: c ← whether the merchant a has an office in the town b (0x5308A0(merchant, town) with nothing
		// made, the two as u16): 1 or 0.
		r.var(3) = tick::facilities_detail::fn_5308a0(r.save, uint16_t(r.var(1)), uint16_t(r.var(2))) >= 0 ? 1 : 0;
		return Step::Next;
	case 0x26:
	case 0x27: {
		// 0x4EF875 (both): among the ships of the human merchants (kind 0), the one in the variable of the byte 1
		// or, with −1, all of them (0 to the merchants' count − 1), those in the state 0 (docked; 0x27: 0xF) with
		// some of the ware of the variable of the byte 2, each merchant's first: one of them, by the sum of their
		// [+0x1E] (u16) modulo how
		// many (a byte), into the variable of the byte 3; −1 if none. Each merchant's ships from his [+0xE] by their
		// [+0x4], while below the ships' count.
		SaveGame& s = r.save;
		const uint16_t state = op == 0x27 ? 0xF : 0;
		const uint32_t who = r.var(1);
		const uint32_t ware = r.var(2);
		const int32_t last = who == 0xFFFFFFFFu ? int32_t(s.globals.u16(global::kWorldMerchantCount)) - 1 : int32_t(who);
		uint16_t found[256];
		uint8_t count = 0;
		uint16_t sum = 0;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		for (int32_t m = who == 0xFFFFFFFFu ? 0 : int32_t(who); m <= last; ++m) {
			if (size_t(m) >= s.merchants.size() || s.merchants[size_t(m)].kind() != 0) {
				continue;
			}
			for (uint16_t id = s.merchants[size_t(m)].first_ship(); id < ships && id < s.ships.size();
				 id = s.ships[id].memory.u16(0x4)) {
				const SavedShip& ship = s.ships[id];
				if (ship.status() == state && ware < 0x40 && ship.memory.u32(0x54 + 4 * ware) != 0) {
					found[count++] = id;
					sum = uint16_t(sum + ship.memory.u16(0x1E));
					break;  // (Each merchant's first such ship: 0x4EF972 goes on to the next merchant.)
				}
			}
		}
		r.var(3) = count > 0 ? found[sum % count] : 0xFFFFFFFFu;
		return Step::Next;
	}
	case 0x2F: {
		// 0x4F0780: b ← the ware the town a lacks the most (0x51BEB0, a byte: 0x1F if none), c ← an amount of it
		// (0x672660[ware], 0 from the ware 20 on). (A town past the towns: the game reads past them.)
		static constexpr uint8_t kAmount[20] = {25, 10, 10, 75, 100, 30, 0, 20, 20, 10, 40, 25, 30, 20, 10, 100, 10, 10, 20, 40};
		const uint32_t town = r.var(1);
		const uint8_t ware = town < r.save.towns.size() ? fn_51beb0(r.save.towns[town]) : 0x1F;
		r.var(2) = ware;
		r.var(3) = ware < 20 ? kAmount[ware] : 0;
		return Step::Next;
	}
	case 0x35:  // 0x4F0A54: v ← the game's detail 6 (the settings' [+0x16], *0x6CC3E8; the sieges' difficulty).
		r.var(1) = r.save.settings.u8(0x16);
		return Step::Next;
	case 0x37:
		// 0x4F0E94: a history event's window to the player (*0x6CC7E8: 0x469380, then 0x469AF0 with 0x16, the event's
		// [+0x8] and [+0xA], and the program's two strings at the u32s of the bytes 1 and 5, its title and its text):
		// the interface's (SaveGame::event_windows), nothing in the world.
		open_event_window(r.save, 0x16, r.e().u16(0x8), r.e().u16(0xA), r.text(1), r.text(5));
		return Step::Next;
	case 0x45: {  // 0x4F167C: b ← whether the town a is besieged ([+0x2C8] & 0x10). (Past the towns: the game reads on.)
		const uint32_t town = r.var(1);
		r.var(2) = town < r.save.towns.size() && (r.save.towns[town].memory.u32(0x2C8) & 0x10) ? 1 : 0;
		return Step::Next;
	}
	case 0x4B: {
		// 0x4F1A0F: d ← what the town c pays for b loads of the ware a (0x52E1D0 on 0x6DE3D8, the sell price of b ·
		// 2000 units, or b · 200 for a ware in barrels, 0x672C14). (A ware or town past theirs: the game reads on.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		const uint32_t ware = r.var(1);
		const uint32_t town = r.var(3);
		if (ware >= uint32_t(kWareCount) || town >= r.save.towns.size()) {
			r.var(4) = 0;
			return Step::Next;
		}
		const int32_t units = int32_t(r.var(2) * (kBarrels[ware] ? 200u : 2000u));
		r.var(4) = uint32_t(tick::game_sell_price(r.save, int(ware), int(town), units));
		return Step::Next;
	}
	case 0x6B: {
		// 0x4ED332: b ← the level of the walls of the town a (0x5252F0; −1 for none). (Past the towns: the game reads
		// on.)
		const uint32_t town = r.var(1);
		const uint8_t level = town < r.save.towns.size() ? tick::facilities_detail::fn_5252f0(r.save, int(town)) : 0;
		r.var(2) = level == 0xFF ? 0xFFFFFFFFu : level;
		return Step::Next;
	}
	case 0xFA: {
		// 0x4ED3A6: a siege of the town v (below the towns' count) when it has walls (0x5252F0 not 0xFF): the operation
		// 0x8E {the town, the army by the year (before 1350 0, before 1400 now & 1, then now % 3), the town 0's [+0x2D4]
		// signed modulo 256, 0} queued (0x54AA70), as 0x635170 does with random numbers.
		SaveGame& s = r.save;
		const uint32_t town = r.var(1);
		if (town >= s.globals.u32(global::kWorldTownCount) || town >= s.towns.size() ||
			tick::facilities_detail::fn_5252f0(s, int(town)) == 0xFF) {
			return Step::Next;
		}
		const uint32_t now = s.globals.u32(global::kWorldTick);
		const uint16_t year = s.globals.u16(global::kWorldYear);
		uint32_t op[5] = {0x8E, town, year < 0x546 ? 0 : year < 0x578 ? now & 1 : now % 3,
			uint32_t(s.towns.empty() ? 0 : s.towns[0].memory.s32(0x2D4) % 256), 0};
		uint8_t bytes[0x14];
		std::memcpy(bytes, op, sizeof(bytes));
		tick::enqueue_operation(s, bytes, sizeof(bytes));
		return Step::Next;
	}
	case 0xF8: {
		// 0x4ED20D: the merchant a gets b (his money [+0x0], signed) and his accounts: b below 0 into his [+0x4BC] (as
		// −b), else his [+0x4B8]. (A merchant past them: the game writes past the array.)
		const uint32_t m = r.var(1);
		if (m >= r.save.merchants.size()) {
			return Step::Next;
		}
		MerchantMemory& mm = r.save.merchants[m].memory;
		const int32_t amount = int32_t(r.var(2));
		mm.s32(0x0) = int32_t(uint32_t(mm.s32(0x0)) + uint32_t(amount));
		if (amount < 0) {
			mm.s32(0x4BC) = int32_t(uint32_t(mm.s32(0x4BC)) - uint32_t(amount));
		} else {
			mm.s32(0x4B8) = int32_t(uint32_t(mm.s32(0x4B8)) + uint32_t(amount));
		}
		return Step::Next;
	}
	case 0xE7:
	case 0xE9:
	case 0xF9: {
		// 0x4ED125 (the three): unless the session's state ([0x6DF31C], 0x4F3690) is set, the operation 0x82 (a pirate
		// attack for the mission, queued: 0x54AA70) {[+0x4] u16 the variable b (0xE9: 0xFFFF), [+0x6] the variable a's
		// second byte, [+0x7] its low byte, [+0x8] u16 the event being run (the event list's [+0x8]), [+0xA] the
		// variable d's number (the operation writes the result there), [+0xB] the variable c, [+0xC] the variable b
		// for 0xE9 (else 0xFF), [+0xD] 1 for 0xE7}; then, either way, d ← −1.
		SaveGame& s = r.save;
		if (s.globals.u32(0x6DF31C) == 0) {
			uint8_t op82[0x14] = {0x82, 0, 0, 0};  // (0x535740 leaves the rest 0.)
			const uint16_t b = op == 0xE9 ? 0xFFFF : uint16_t(r.var(2));
			std::memcpy(op82 + 4, &b, 2);
			op82[6] = uint8_t(r.var(1) >> 8);
			op82[7] = uint8_t(r.var(1));
			const uint16_t event = s.globals.u16(0x6DD744);
			std::memcpy(op82 + 8, &event, 2);
			op82[0xA] = r.b(4);
			op82[0xB] = uint8_t(r.var(3));
			op82[0xC] = op == 0xE9 ? uint8_t(r.var(2)) : 0xFF;
			op82[0xD] = op == 0xE7 ? 1 : 0;
			tick::enqueue_operation(s, op82, sizeof(op82));
		}
		r.var(4) = 0xFFFFFFFFu;
		return Step::Next;
	}
	case 0xE8: {
		// 0x4ED086: the merchant v (as a u16) told: the ticker line 0x26 with his home town (0x548CA0) and his window
		// (*0x6CC7E8: 0x469380, 0x469AF0 with 0x1D, the interface's). A merchant past the count: the game jumps back
		// to the same instruction (0x4F2C97 without a step) and hangs there, a game bug (the roadmap's list); p3vita
		// ends the script.
		SaveGame& s = r.save;
		const uint16_t m = uint16_t(r.var(1));
		if (m >= s.globals.u16(global::kWorldMerchantCount) || m >= s.merchants.size()) {
			// Fixed behind fix_game_bugs (the user's word, 21-11-2026): nobody to tell, the script goes on.
			return fix_game_bugs() ? Step::Next : Step::End;
		}
		send_ticker(s, m, 0x26, s.merchants[m].memory.u8(0x19));
		open_event_window(s, 0x1D, m, 0, std::string(), std::string());
		return Step::Next;
	}
	case 0xF1: {
		// 0x4EE1CD: the ship a's extra loads ([+0x156], loads that aren't wares) by b: with b above 0, c ← 0x518640 (1
		// if the room is there: the capacity [+0x10] − its loads · 2000 − [+0x11C] − [+0x118] at least b · 2000; then
		// [+0x156] += b and [+0x118] += its new loads · 2000 — the new count, not b: it looks like a game bug, the hold
		// recalculated later puts it right — and 0x517770 with 4; else 0); otherwise 0x5186D0 with −b's low byte (the
		// loads down by it, to 0 if fewer, and [+0x118] − the loads left · 2000, or recalculated (0x5182B0) when it
		// isn't above the loads taken · 2000; then 0x517770 with 4). (A ship past them: the game reads past the array.)
		SaveGame& s = r.save;
		const uint32_t ship = r.var(1);
		if (ship >= s.ships.size()) {
			return Step::Next;
		}
		ShipMemory& m = s.ships[ship].memory;
		const int32_t by = int32_t(r.var(2));
		if (by > 0) {
			const uint8_t n = uint8_t(by);
			const int32_t room = int32_t(uint32_t(m.s32(0x10)) - uint32_t(m.u8(0x156)) * 2000u - uint32_t(m.s32(0x11C)) -
				uint32_t(m.s32(0x118)));
			uint8_t done = 0;
			if (room >= int32_t(uint32_t(n) * 2000u)) {
				m.u8(0x156) = uint8_t(m.u8(0x156) + n);
				// GAME BUG (0x518640): the new count of loads added, not the loads added. Fixed behind fix_game_bugs (the
				// user's word, 21-11-2026).
				m.s32(0x118) = int32_t((fix_game_bugs() ? uint32_t(n) : uint32_t(m.u8(0x156))) * 2000u + uint32_t(m.s32(0x118)));
				tick::ship_ai_detail::fn_517770(s, int(ship), 4);
				done = 1;
			}
			r.var(3) = done;
		} else {
			const uint8_t n = uint8_t(-int8_t(uint8_t(by)));
			const uint8_t loads = m.u8(0x156);
			if (loads < n) {
				m.u8(0x156) = 0;
				recalculate_cargo(s.ships[ship]);
			} else {
				m.u8(0x156) = uint8_t(loads - n);
				if (m.s32(0x118) <= int32_t(uint32_t(n) * 2000u)) {
					recalculate_cargo(s.ships[ship]);
				} else {
					// GAME BUG (0x5186D0): the loads left taken away, not the loads taken. Fixed behind fix_game_bugs.
					m.s32(0x118) = int32_t(uint32_t(m.s32(0x118)) - (fix_game_bugs() ? uint32_t(n) : uint32_t(m.u8(0x156))) * 2000u);
				}
			}
			tick::ship_ai_detail::fn_517770(s, int(ship), 4);
		}
		return Step::Next;
	}
	case 0xF2: {
		// 0x4EE1A2: the ship a's [+0x157] += b (a byte; 0 from 0x7F on), then 0x517770 with 4 (0x4F3790). (A ship past
		// them: the game reads past the array.)
		SaveGame& s = r.save;
		const uint32_t ship = r.var(1);
		if (ship >= s.ships.size()) {
			return Step::Next;
		}
		ShipMemory& m = s.ships[ship].memory;
		m.u8(0x157) = uint8_t(m.u8(0x157) + uint8_t(r.var(2)));
		if (m.u8(0x157) >= 0x7F) {
			m.u8(0x157) = 0;
		}
		tick::ship_ai_detail::fn_517770(s, int(ship), 4);
		return Step::Next;
	}
	case 0xF3: {
		// 0x4EE155: the ship a, unless lost (the state 0x11): [+0x3F] ← b's low byte and [+0x3D] |= 2. (A ship past them:
		// the game reads past the array.)
		const uint32_t ship = r.var(1);
		if (ship < r.save.ships.size() && r.save.ships[ship].memory.u16(0x134) != 0x11) {
			ShipMemory& m = r.save.ships[ship].memory;
			m.u8(0x3F) = uint8_t(r.var(2));
			m.u8(0x3D) |= 2;
		}
		return Step::Next;
	}
	case 0xF4: {
		// 0x4EE08A: c loads of the ware b (×2000; ×200 in barrels, 0x672C14) into the ship a's hold ([+0x54 + 4 ·
		// ware]): a negative c takes them out (the hold to 0 if it has fewer); a positive one at most the room
		// (0x5182B0), rounded down to whole loads or barrels (a signed remainder; a negative room takes out). Then
		// 0x5182B0 and 0x517770 with 4. (A ship or ware past theirs: the game reads past them.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		SaveGame& s = r.save;
		const uint32_t ship = r.var(1);
		const uint32_t ware = r.var(2);
		if (ship >= s.ships.size() || ware >= uint32_t(kWareCount)) {
			return Step::Next;
		}
		SavedShip& sh = s.ships[ship];
		const int32_t unit = kBarrels[ware] ? 200 : 2000;
		int32_t amount = int32_t(r.var(3) * uint32_t(unit));
		int32_t& cargo = sh.memory.s32(0x54 + 4 * ware);
		if (amount < 0) {
			cargo = cargo < int32_t(0u - uint32_t(amount)) ? 0 : int32_t(uint32_t(amount) + uint32_t(cargo));
		} else {
			const int32_t room = recalculate_cargo(sh);
			if (room < amount) {
				amount = recalculate_cargo(sh);
			}
			amount -= amount % unit;
			cargo = int32_t(uint32_t(cargo) + uint32_t(amount));
		}
		recalculate_cargo(sh);
		tick::ship_ai_detail::fn_517770(s, int(ship), 4);
		return Step::Next;
	}
	case 0xF6: {
		// 0x4EDF3F: a letter of the treasure map to the merchant b: its type 0x45 + (e & 1) (a piece or the map), [+0x5]
		// the variable d's low byte, [+0x8] 0, [+0xA] the variable c, [+0xC] and [+0xE] the treasure spot a's x and y
		// (0x672340: u16 of the u32s; past the 100 the game reads the tables after it: here 0). Then the next section
		// (the handler steps [+0x14] itself and takes the jump's way, 0x4F2C97).
		Letter letter(uint8_t(0x45 + (r.var(5) & 1)));
		letter.entry.u8(5) = uint8_t(r.var(4));
		letter.entry.u16(8) = 0;
		letter.entry.u16(0xA) = uint16_t(r.var(3));
		uint16_t x = 0;
		uint16_t y = 0;
		treasure_spot(r.var(1), x, y);
		letter.entry.u16(0xC) = x;
		letter.entry.u16(0xE) = y;
		send_letter(r.save, int32_t(r.var(2)), letter);
		return Step::Next;
	}
	case 0x3A:  // 0x4F0FCF: the missions' hold on the ship a (a u16): with b set one more (0x50DF40), else one less (0x50DF70).
		if (r.var(2) != 0) {
			fn_50df40(r.save, uint16_t(r.var(1)));
		} else {
			fn_50df70(r.save, uint16_t(r.var(1)));
		}
		return Step::Next;
	case 0x3B: {  // 0x4F1001: b ← the ship a's sailors ([+0x40]). (A ship past them: the game reads past the array.)
		const uint32_t ship = r.var(1);
		r.var(2) = ship < r.save.ships.size() ? r.save.ships[ship].memory.u16(0x40) : 0;
		return Step::Next;
	}
	case 0x28: {
		// 0x4EF9DF: b ← the merchants' count, then, for a ship a (a u16) below the ships' count with some hull ([+0x18]
		// above 0, signed), its owner ([+0x0]).
		SaveGame& s = r.save;
		r.var(2) = s.globals.u16(global::kWorldMerchantCount);
		const uint16_t ship = uint16_t(r.var(1));
		if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size() && s.ships[ship].memory.s32(0x18) > 0) {
			r.var(2) = s.ships[ship].memory.u8(0x0);
		}
		return Step::Next;
	}
	case 0x2A: {
		// 0x4EFDDF: c ← whether the ship b (a u16, below the ships' count) is in the town a (its [+0x39], a byte) in a
		// state below 2, 4 to 8 or 0x10; 0 otherwise.
		SaveGame& s = r.save;
		const uint16_t ship = uint16_t(r.var(2));
		uint32_t in = 0;
		if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size() &&
			s.ships[ship].memory.u8(0x39) == uint8_t(r.var(1))) {
			const uint16_t state = s.ships[ship].memory.u16(0x134);
			in = state < 2 || (state >= 4 && state <= 8) || state == 0x10 ? 1 : 0;
		}
		r.var(3) = in;
		return Step::Next;
	}
	case 0x42: {
		// 0x4F1514: b ← the ship a's hull in hundredths ([+0x18] · 100 / [+0x14], signed), 1 for a ship with some hull
		// that rounds to 0. (A ship past them: the game reads past the array; a [+0x14] of 0: it divides by 0.)
		const uint32_t ship = r.var(1);
		if (ship >= r.save.ships.size()) {
			r.var(2) = 0;
			return Step::Next;
		}
		const ShipMemory& m = r.save.ships[ship].memory;
		const int32_t max = m.s32(0x14);
		const int32_t hull = int32_t(uint32_t(m.s32(0x18)) * 100u);
		int32_t percent = max != 0 && !(max == -1 && hull == INT32_MIN) ? hull / max : 0;
		if (percent == 0 && m.s32(0x18) > 0) {
			percent = 1;
		}
		r.var(2) = uint32_t(percent);
		return Step::Next;
	}
	case 0x51: {
		// 0x4F1DCA: the first ship whose [+0x42] is v (a u16) in the state 0x12 (a pirate alone at sea) sinks: its hull
		// [+0x18] to 0 and 0x517770 with 0x100.
		SaveGame& s = r.save;
		const uint16_t which = uint16_t(r.var(1));
		const uint16_t ships = s.globals.u16(global::kShipCount);
		for (uint16_t i = 0; i < ships && i < s.ships.size(); ++i) {
			ShipMemory& m = s.ships[i].memory;
			if (m.u16(0x42) == which && m.u16(0x134) == 0x12) {
				m.s32(0x18) = 0;
				tick::ship_ai_detail::fn_517770(s, int(i), 0x100);
				break;
			}
		}
		return Step::Next;
	}
	case 0x6E: {
		// 0x4F03AC: of the merchant a's ships (from his [+0xE] by [+0x4], below the ships' count) in the town b (its
		// [+0x39], a byte) in a state below 4 without the bit 1 of [+0x136] — and, of a type ([+0xE]) above 1, unless
		// the town e (a byte) has the bit 1 of its [+0x2C8] — the one with the most room (0x5182B0, compared unsigned:
		// an overloaded ship's negative room wins): c ← it, d ← its room / 2000 (unsigned); c −1 and d 0 if none. (A
		// merchant or town past theirs: the game reads past them.)
		SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		const uint8_t town = uint8_t(r.var(2));
		const uint8_t gate = uint8_t(r.var(5));
		r.var(3) = 0xFFFFFFFFu;
		r.var(4) = 0;
		uint32_t best = 0;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			SavedShip& sh = s.ships[id];
			const ShipMemory& m = sh.memory;
			if (m.u8(0x39) != town || m.u16(0x134) >= 4 || (m.u8(0x136) & 1)) {
				continue;
			}
			if (m.u8(0xE) >= 2 && gate < s.towns.size() && (s.towns[gate].memory.u32(0x2C8) & 1)) {
				continue;
			}
			const uint32_t room = uint32_t(recalculate_cargo(sh));
			if (room > best) {
				best = uint32_t(recalculate_cargo(sh));
				r.var(3) = id;
				r.var(4) = best / 2000;
			}
		}
		return Step::Next;
	}
	case 0x22: {
		// 0x4EF518: v ← (now + the event list's [+0x8]) · (the town 3's [+0x2D4] + 3) (32 bits, signed), modulo 100
		// (unsigned).
		const SaveGame& s = r.save;
		uint32_t n = s.globals.u32(global::kWorldTick) + s.globals.u16(0x6DD744);
		n *= uint32_t((s.towns.size() > 3 ? s.towns[3].memory.s32(0x2D4) : 0) + 3);
		r.var(1) = n % 100;
		return Step::Next;
	}
	case 0x1F: {
		// 0x4EF788: c ← −1, then the first ship of the merchant a (a u16 below the count; from his [+0xE] by [+0x4],
		// below the ships' count) near the treasure spot b (a u16, 0x672340): the squares of its [+0x1E] and [+0x22]
		// (s16) less the spot's x and y below 27 (80 in the mission 308). (A spot past the 100: the game reads the
		// tables after it; here none is near.)
		SaveGame& s = r.save;
		r.var(3) = 0xFFFFFFFFu;
		const uint16_t who = uint16_t(r.var(1));
		uint16_t x = 0;
		uint16_t y = 0;
		if (who >= s.globals.u16(global::kWorldMerchantCount) || who >= s.merchants.size() ||
			!treasure_spot(uint16_t(r.var(2)), x, y)) {
			return Step::Next;
		}
		const int32_t near = r.e().u16(0x10) == 0x134 ? 0x50 : 0x1B;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		for (uint16_t id = s.merchants[who].first_ship(); id < ships && id < s.ships.size();
			 id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			const int32_t dx = int32_t(int16_t(m.u16(0x1E))) - int32_t(x);
			const int32_t dy = int32_t(int16_t(m.u16(0x22))) - int32_t(y);
			if (int32_t(uint32_t(dy) * uint32_t(dy) + uint32_t(dx) * uint32_t(dx)) < near) {
				r.var(3) = id;
				break;
			}
		}
		return Step::Next;
	}
	case 0x2C: {
		// 0x4F0692: c ← the state of the captain b (@fn 0x4D7770 on the mailbox, for the merchant a): 0 when b is −1;
		// for a captain (b's low u16 below the count, his [+0x3] its third byte and his [+0x2] its fourth), 2 if the
		// merchant (below the count) has in his chain (at most the mailbox's count of steps) a letter 0x54 for him
		// ([+0xA] b's low u16, [+0x8] its high one), else 0 if a ship of his ([+0x42]) sails as a pirate (the state
		// 0x12), else 1; 1 for anything else.
		SaveGame& s = r.save;
		const GlobalMemory& g = s.globals;
		const uint32_t key = r.var(2);
		const uint32_t who = r.var(1);
		const uint16_t captain = uint16_t(key);
		uint32_t state = 1;
		if (key == 0xFFFFFFFFu) {
			state = 0;
		} else if (captain < g.u16(global::kCaptainCount) && captain < s.captains.size() &&
				   s.captains[captain].u8(0x3) == uint8_t(key >> 16) && s.captains[captain].u8(0x2) == uint8_t(key >> 24)) {
			bool letter = false;
			if (who < g.u16(global::kWorldMerchantCount) && who < s.merchants.size()) {
				const uint16_t count = g.u16(0x6DD736);
				uint32_t at = s.merchants[who].memory.u16(0xA);
				for (int32_t left = count; at < count && at < s.mail.size() && left > 0; --left) {
					const GameMemory<0x10>& m = s.mail[at];
					if (m.u8(4) == 0x54 && m.u16(0xA) == captain && m.u16(0x8) == uint16_t(key >> 16)) {
						letter = true;
						break;
					}
					at = m.u16(6);
				}
			}
			if (letter) {
				state = 2;
			} else {
				const uint16_t ships = g.u16(global::kShipCount);
				for (uint16_t i = 0; i < ships && i < s.ships.size(); ++i) {
					if (s.ships[i].memory.u16(0x42) == captain && s.ships[i].memory.u16(0x134) == 0x12) {
						state = 0;
						break;
					}
				}
			}
		}
		r.var(3) = state;
		return Step::Next;
	}
	case 0x41: {
		// 0x4F1409: the ship b's hull set to a % of its full hull ([+0x18] = a · [+0x14] / 100, signed) and 0x517770 with
		// 0x100, c ← 1, when its state (in a convoy, its guide's: the convoy's [+0x10]) is below 4 or 8, 9, 0xF, 0x12 or
		// 0x14; else c ← 0. (A ship past them: the game reads past the array.)
		SaveGame& s = r.save;
		const uint32_t ship = r.var(2);
		if (ship >= s.ships.size()) {
			r.var(3) = 0;
			return Step::Next;
		}
		ShipMemory& m = s.ships[ship].memory;
		uint16_t state = m.u16(0x134);
		const uint16_t convoy = m.u16(0x8);
		if (convoy < s.convoy_count() && convoy < s.convoys.size()) {
			const uint16_t guide = s.convoys[convoy].u16(0x10);
			state = guide < s.ships.size() ? s.ships[guide].memory.u16(0x134) : 0;
		}
		if (state < 4 || state == 8 || state == 9 || state == 0xF || state == 0x12 || state == 0x14) {
			m.s32(0x18) = int32_t(r.var(1) * uint32_t(m.s32(0x14))) / 100;
			tick::ship_ai_detail::fn_517770(s, int(ship), 0x100);
			r.var(3) = 1;
		} else {
			r.var(3) = 0;
		}
		return Step::Next;
	}
	case 0x46: {
		// 0x4F16B3: a commission for the town a: a new event (0x4D8CF0 at now + 1, the queue's [+0x4] 0 meanwhile) of
		// the kind 5 with [+0x8] a, [+0x9] b, [+0xA] 0xFF, [+0xB] b, [+0xC] now, [+0x10] 8, [+0x11] 0, [+0x12] and
		// [+0x14] the low halves of the [+0x1C] and [+0x20] of the ships' object's ship [+0xEA] (else [+0xE8], else the
		// ship 0), [+0x16] 0xFF.
		SaveGame& s = r.save;
		GlobalMemory& g = s.globals;
		const uint32_t now = g.u32(global::kWorldTick);
		g.u32(0x6DD740) = 0;
		const uint16_t made = tick::events_detail::fn_4d8cf0(s, now + 1);
		g.u32(0x6DD740) = 1;
		const uint16_t ships = g.u16(global::kShipCount);
		uint16_t ship = g.u16(global::kShips + 0xEA);
		if (ship >= ships) {
			ship = g.u16(global::kShips + 0xE8) < ships ? g.u16(global::kShips + 0xE8) : 0;
		}
		GameMemory<0x18>& e = s.events[made];
		e.u16(0x6) = 5;
		e.u8(0x8) = uint8_t(r.var(1));
		e.u8(0x9) = uint8_t(r.var(2));
		e.u8(0xA) = 0xFF;
		e.u8(0xB) = uint8_t(r.var(2));
		e.u32(0xC) = now;
		e.u8(0x10) = 8;
		e.u8(0x11) = 0;
		e.u16(0x12) = ship < s.ships.size() ? s.ships[ship].memory.u16(0x1C) : 0;
		e.u16(0x14) = ship < s.ships.size() ? s.ships[ship].memory.u16(0x20) : 0;
		e.u16(0x16) = 0xFF;
		return Step::Next;
	}
	case 0x47:
	case 0x48: {
		// 0x4F17C0 and 0x4F188D: the office of the merchant a in the town b (0x5308A0 with nothing made, the two as
		// u16): 0x47 d ← its stock of the ware c ([+0x4 + 4 · c]) in loads (/ 2000) or barrels (/ 200, 0x672C14),
		// signed; 0x48 its [+0x2E8] += d loads (· 2000) or barrels (· 200) of c. (No office: the game reads through a
		// null pointer; a ware past them: past the tables.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		SaveGame& s = r.save;
		const int office = tick::facilities_detail::fn_5308a0(s, uint16_t(r.var(1)), uint16_t(r.var(2)));
		const uint32_t ware = r.var(3);
		if (office < 0 || size_t(office) >= s.offices.size() || ware >= uint32_t(kWareCount)) {
			if (op == 0x47) {
				r.var(4) = 0;
			}
			return Step::Next;
		}
		OfficeMemory& o = s.offices[size_t(office)].memory;
		if (op == 0x47) {
			r.var(4) = uint32_t(o.s32(4 + 4 * ware) / (kBarrels[ware] ? 200 : 2000));
		} else {
			o.s32(0x2E8) = int32_t(uint32_t(o.s32(0x2E8)) + r.var(4) * (kBarrels[ware] ? 200u : 2000u));
		}
		return Step::Next;
	}
	case 0x49: {
		// 0x4F192D: c ← what b loads (or barrels) of the ware a are worth to the pirates: b (a float) · 2000 (200 in
		// barrels) · 0x673A18[a], truncated (__ftol, at the double precision the game runs the x87). (A ware past them:
		// past the tables.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		static constexpr float kWorth[kWareCount] = {0.055000003f, 0.47855002f, 0.22005001f, 0.174f, 0.1425f, 0.55f,
			1.4f, 1.1f, 1.034f, 3.3825f, 0.41249999f, 0.027500002f, 1.278f, 1.12f, 0.44000003f, 0.278f, 0.44000003f,
			0.22000001f, 0.85499996f, 0.039900005f, 10.0f, 8.0f, 12.0f, 14.0f};
		const uint32_t ware = r.var(1);
		if (ware >= uint32_t(kWareCount)) {
			r.var(3) = 0;
			return Step::Next;
		}
		const double worth = double(float(int32_t(r.var(2)))) * double(float(kBarrels[ware] ? 200 : 2000)) *
			double(kWorth[ware]);
		r.var(3) = uint32_t(int32_t(worth));
		return Step::Next;
	}
	case 0x4C: {
		// 0x4EE30B: c loads (or barrels) of the ware b (a byte) into the town a's stock (a byte; [+0x4 + 4 · ware]), out
		// with c negative (at most what it has); d ← what moved, in loads or barrels. (A town or ware past theirs: the
		// game reads past them.)
		SaveGame& s = r.save;
		const uint8_t town = uint8_t(r.var(1));
		const uint8_t ware = uint8_t(r.var(2));
		if (town >= s.towns.size() || ware >= kWareCount) {
			r.var(4) = 0;
			return Step::Next;
		}
		r.var(4) = uint32_t(move_stock(s.towns[town].memory.s32(4 + 4 * ware), ware, r.var(3)));
		return Step::Next;
	}
	case 0xEE: {
		// 0x4EE44A: the same into the office of the merchant a in the town b (bytes; 0x5308A0 with nothing made): d
		// loads (or barrels) of the ware c, e ← what moved; 0 without an office.
		SaveGame& s = r.save;
		const int office = tick::facilities_detail::fn_5308a0(s, uint8_t(r.var(1)), uint8_t(r.var(2)));
		const uint8_t ware = uint8_t(r.var(3));
		if (office < 0 || size_t(office) >= s.offices.size() || ware >= kWareCount) {
			r.var(5) = 0;
			return Step::Next;
		}
		r.var(5) = uint32_t(move_stock(s.offices[size_t(office)].memory.s32(4 + 4 * ware), ware, r.var(4)));
		return Step::Next;
	}
	case 0x4D: {
		// 0x4F1A96: the merchant a's float [+0x120 + 12 · c] += b / 1000 (floats; 0x4F3770). (Past his memory: the game
		// writes on.)
		SaveGame& s = r.save;
		const uint32_t m = r.var(1);
		const size_t at = 0x120 + 12 * size_t(r.var(3));
		if (m < s.merchants.size() && at + 4 <= MerchantMemory::kSize) {
			float& f = s.merchants[m].memory.f32(at);
			f = f + float(int32_t(r.var(2))) / 1000.0f;
		}
		return Step::Next;
	}
	case 0x4E: {  // 0x4F1B13: b ← the ship a's used hold in barrels ([+0x118] / 200, signed). (Past them: read on.)
		const uint32_t ship = r.var(1);
		r.var(2) = ship < r.save.ships.size() ? uint32_t(r.save.ships[ship].memory.s32(0x118) / 200) : 0;
		return Step::Next;
	}
	case 0x50: {
		// 0x4F1C74: e ← the sum over the merchant a's letters 0x72 for b (a u16 in their [+0x8]) dated (0x531260 on
		// their day, month & 0x7F and year) at c's tick with its low byte cleared or later (unsigned) of, by the bits
		// of d, 1 their [+0xE], 2 their [+0xC], 4 their [+0xA]. (A merchant past them: the game reads past the array.)
		SaveGame& s = r.save;
		r.var(5) = 0;
		const uint32_t who = r.var(1);
		if (who >= s.merchants.size()) {
			return Step::Next;
		}
		const uint16_t which = uint16_t(r.var(2));
		const uint32_t from = r.var(3) & 0xFFFFFF00u;
		const uint8_t bits = uint8_t(r.var(4));
		const uint16_t count = s.globals.u16(kMailCount);
		uint32_t sum = 0;
		uint32_t at = s.merchants[who].memory.u16(0xA);
		for (uint32_t guard = 0; at < count && at < s.mail.size() && guard < 0x10000; ++guard) {
			const GameMemory<0x10>& m = s.mail[at];
			if (m.u8(4) == 0x72 && m.u16(8) == which && fn_531260(m.u8(0), uint8_t(m.u8(1) & 0x7F), m.u16(2)) >= from) {
				sum += (bits & 1) ? m.u16(0xE) : 0;
				sum += (bits & 2) ? m.u16(0xC) : 0;
				sum += (bits & 4) ? m.u16(0xA) : 0;
			}
			at = m.u16(6);
		}
		r.var(5) = sum;
		return Step::Next;
	}
	case 0x54: {
		// 0x4EFA54: c ← −1, then the first ship of the merchant a (from his [+0xE] by [+0x4], below the ships' count) in
		// the town b (its [+0x39]) that can lead a convoy (0x519C40), with its [+0x136] 0 and a state below 4. (A
		// merchant past them: the game reads past the array.)
		SaveGame& s = r.save;
		r.var(3) = 0xFFFFFFFFu;
		const uint32_t who = r.var(1);
		const uint32_t town = r.var(2);
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			if (m.u8(0x39) == town && tick::ship_ai_detail::fn_519c40(s, id) && m.u8(0x136) == 0 && m.u16(0x134) < 4) {
				r.var(3) = id;
				break;
			}
		}
		return Step::Next;
	}
	case 0x61: {
		// 0x4F2512: the merchant a's [+0x16] (s16) + b (a s16), held at 0x7FFF and −0x8000 (0x4F36E0). (A merchant
		// past them: the game writes past the array.)
		const uint32_t who = r.var(1);
		if (who < r.save.merchants.size()) {
			uint16_t& v = r.save.merchants[who].memory.u16(0x16);
			const int32_t now = int16_t(v);
			const int32_t by = int16_t(uint16_t(r.var(2)));
			if (by > 0) {
				v = now < 0x7FFF - by ? uint16_t(now + by) : 0x7FFF;
			} else {
				v = now + 0x8000 > -by ? uint16_t(now + by) : 0x8000;
			}
		}
		return Step::Next;
	}
	case 0x69: {
		// 0x4F2A89: a new event (0x4D8CF0 at now + 1, the queue's [+0x4] 0 meanwhile) of the kind 0xF with [+0x8] now's
		// low half, [+0xA] the variable a's low byte, [+0xC] b's, [+0xB] c's.
		SaveGame& s = r.save;
		GlobalMemory& g = s.globals;
		const uint32_t now = g.u32(global::kWorldTick);
		g.u32(0x6DD740) = 0;
		const uint16_t made = tick::events_detail::fn_4d8cf0(s, now + 1);
		g.u32(0x6DD740) = 1;
		GameMemory<0x18>& e = s.events[made];
		e.u16(0x8) = uint16_t(now);
		e.u8(0xA) = uint8_t(r.var(1));
		e.u8(0xC) = uint8_t(r.var(2));
		e.u8(0xB) = uint8_t(r.var(3));
		e.u16(0x6) = 0xF;
		return Step::Next;
	}
	case 0x6A: {
		// 0x4F2B3A: c ← 0, then, for b not negative, the (b + 1)th merchant (by number) with an office in the town a (a
		// u16; 0x5308A0 with nothing made), or the last there is.
		SaveGame& s = r.save;
		r.var(3) = 0;
		int32_t left = int32_t(r.var(2));
		const uint16_t town = uint16_t(r.var(1));
		for (uint16_t m = 0; left >= 0 && m < s.globals.u16(global::kWorldMerchantCount); ++m) {
			if (tick::facilities_detail::fn_5308a0(s, m, town) >= 0) {
				r.var(3) = m;
				--left;
			}
		}
		return Step::Next;
	}
	case 0x6C: {
		// 0x4F2BDA: the ship a (a byte, below the ships' count): the bit 0x40 of its [+0x136] set with b's low byte, else
		// cleared.
		SaveGame& s = r.save;
		const uint8_t ship = uint8_t(r.var(1));
		if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size()) {
			uint8_t& f = s.ships[ship].memory.u8(0x136);
			f = uint8_t(r.var(2)) != 0 ? uint8_t(f | 0x40) : uint8_t(f & 0xBF);
		}
		return Step::Next;
	}
	case 0x6D: {
		// 0x4EFF63: c ← −1, then, for the merchant a below the count (signed), his ship (from his [+0xE] by [+0x4]) in the
		// town b (a byte, its [+0x39]) in a state below 4 without the bit 1 of [+0x136] — of a type above 1, unless the
		// town d (a byte) has the bit 1 of [+0x2C8] — with the most firepower ([+0x120], signed, above −1).
		SaveGame& s = r.save;
		r.var(3) = 0xFFFFFFFFu;
		const int32_t who = int32_t(r.var(1));
		if (who >= int32_t(s.globals.u16(global::kWorldMerchantCount)) || who < 0 || size_t(who) >= s.merchants.size()) {
			return Step::Next;  // (Negative: the game reads before the array.)
		}
		const uint8_t town = uint8_t(r.var(2));
		const uint8_t gate = uint8_t(r.var(4));
		int32_t best = -1;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		for (uint16_t id = s.merchants[size_t(who)].first_ship(); id < ships && id < s.ships.size();
			 id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			if (m.u8(0x39) != town || m.u16(0x134) >= 4 || (m.u8(0x136) & 1)) {
				continue;
			}
			if (m.u8(0xE) >= 2 && gate < s.towns.size() && (s.towns[gate].memory.u32(0x2C8) & 1)) {
				continue;
			}
			if (m.s32(0x120) > best) {
				best = m.s32(0x120);
				r.var(3) = id;
			}
		}
		return Step::Next;
	}
	case 0x6F: {
		// 0x4EFCB9: as 0x29, for the ship f (a u16): the town after d (0x533210 on d with a, b and c left out, wandering
		// by e, the ship's type and towns' bit 1 left out too); then a ← b, b ← c, c ← d and d ← it.
		const uint32_t seen[3] = {r.var(1), r.var(2), r.var(3)};
		const uint8_t next = fn_533210(r.save, r.var(4), seen, 3, r.var(5) != 0, uint16_t(r.var(6)));
		r.var(1) = r.var(2);
		r.var(2) = r.var(3);
		r.var(3) = r.var(4);
		r.var(4) = next;
		return Step::Next;
	}
	case 0x08: {
		// 0x4EED7B: v ← in a game of more than one human (the settings' [+0xC] above 1) the human merchant (kind 0) with
		// the most [+0x46C] (signed, above −2³¹; none: the game keeps an uninitialized byte of its frame, here 0),
		// else the player (*0x6DFC14), as a byte.
		SaveGame& s = r.save;
		uint8_t who = 0;
		if (s.settings.u8(0xC) > 1) {
			int32_t best = INT32_MIN;
			for (uint16_t m = 0; m < s.globals.u16(global::kWorldMerchantCount) && m < s.merchants.size(); ++m) {
				const MerchantMemory& mm = s.merchants[m].memory;
				if (mm.u16(0x8) == 0 && mm.s32(0x46C) > best) {
					best = mm.s32(0x46C);
					who = uint8_t(m);
				}
			}
		} else {
			who = s.globals.u8(0x6DFC14);
		}
		r.var(1) = who;
		return Step::Next;
	}
	case 0x2E: {
		// 0x4F0711: c ← the merchant a's reputation in the town b as 16.16 (@fn 0x4F3740: his float [+0x2FC + 4 · b] ·
		// 65536, truncated). (Past them: the game reads on.)
		const uint32_t m = r.var(1);
		const size_t at = 0x2FC + 4 * size_t(r.var(2));
		r.var(3) = m < r.save.merchants.size() && at + 4 <= MerchantMemory::kSize
			? uint32_t(int32_t(double(r.save.merchants[m].memory.f32(at)) * 65536.0))
			: 0;
		return Step::Next;
	}
	case 0x56:  // 0x4F1F14: v ← the Hanse's town (the world's [+0x8E]).
		r.var(1) = r.save.globals.u8(global::kWorld + 0x8E);
		return Step::Next;
	case 0x58: {  // 0x4F1F2C: b ← the variable whose number a holds. (Past them: the game reads past the buffer.)
		const uint32_t k = r.var(1);
		r.var(2) = k < r.vars.size() ? r.vars[k] : 0;
		return Step::Next;
	}
	case 0x59: {  // 0x4F1F47: the variable whose number a holds ← b. (Past them: the game writes past the buffer.)
		const uint32_t k = r.var(1);
		const uint32_t v = r.var(2);
		if (k < r.vars.size()) {
			r.vars[k] = v;
		}
		return Step::Next;
	}
	case 0xEB: {
		// 0x4EE984: the ship a (a u16 below the ships' count): its sailors ([+0x40]) ← b (a u16), its hold again
		// (0x5182B0).
		SaveGame& s = r.save;
		const uint16_t ship = uint16_t(r.var(1));
		if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size()) {
			s.ships[ship].memory.u16(0x40) = uint16_t(r.var(2));
			recalculate_cargo(s.ships[ship]);
		}
		return Step::Next;
	}
	case 0x3E: {
		// 0x4F11A5: c ← the ship a's cargo of the ware b ([+0x54 + 4 · b]) in loads (/ 2000) or barrels (/ 200,
		// 0x672C14), signed. (A ship or ware past theirs: the game reads past them.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		const uint32_t ship = r.var(1);
		const uint32_t ware = r.var(2);
		r.var(3) = ship < r.save.ships.size() && ware < uint32_t(kWareCount)
			? uint32_t(r.save.ships[ship].memory.s32(0x54 + 4 * ware) / (kBarrels[ware] ? 200 : 2000))
			: 0;
		return Step::Next;
	}
	case 0x5A:
	case 0x57: {
		// 0x4F00AC and 0x4F01AA: of the merchant a's ships (from his [+0xE] by [+0x4], below the ships' count) in the
		// town b (a byte, their [+0x39]) in a state below 4 without the bit 1 of [+0x136]: 0x5A d ← the one with the
		// most of the ware c (a byte; [+0x54 + 4 · c], unsigned, above 0); 0x57 c ← the one whose speed (0x5170F0) is
		// above the record (unsigned, from 0), the record then its firepower [+0x120] — not its speed: it looks like a
		// game bug (the roadmap's list). −1 if none. (A merchant past them: the game reads past the array.)
		SaveGame& s = r.save;
		const uint32_t out = op == 0x5A ? 4 : 3;
		r.var(out) = 0xFFFFFFFFu;
		const uint32_t who = r.var(1);
		const uint8_t town = uint8_t(r.var(2));
		const uint8_t ware = uint8_t(r.var(3));
		uint32_t best = 0;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const SavedShip& sh = s.ships[id];
			const ShipMemory& m = sh.memory;
			if (m.u8(0x39) != town || m.u16(0x134) >= 4 || (m.u8(0x136) & 1)) {
				continue;
			}
			if (op == 0x5A) {
				const uint32_t cargo = ware < 0x40 ? m.u32(0x54 + 4 * ware) : 0;
				if (cargo > best) {
					best = cargo;
					r.var(out) = id;
				}
			} else if (Sailing::speed(sh) > best) {
				// GAME BUG (0x4F01AA): the record takes its firepower. Fixed behind fix_game_bugs (the user's word,
				// 21-11-2026): its speed, the fastest ship.
				best = fix_game_bugs() ? Sailing::speed(sh) : m.u32(0x120);
				r.var(out) = id;
			}
		}
		return Step::Next;
	}
	case 0x36: {
		// 0x4F0A6F: b ← one of the merchant a's ships (from his [+0xE] by [+0x4], below the ships' count) out of a convoy
		// with hull ([+0x18] above 0) and sailors ([+0x40]) in the states of the mode c (0 the state 0xF, 1 up to 3,
		// above 1 either; another none): (now + the event list's [+0x8] + the town 0's [+0x2D4]) modulo how many (a
		// u16, unsigned) of them, counted again in a second pass whose convoy check is `jbe` where the first's is `jb`
		// (a ship of the convoy number equal to the count passes the first, not the second), and when that pass ends
		// before the pick, the list's end ([+0x4], a u16). −1 if none.
		SaveGame& s = r.save;
		const GlobalMemory& g = s.globals;
		const uint32_t who = r.var(1);
		const int32_t mode = int32_t(r.var(3));
		const uint16_t ships = g.u16(global::kShipCount);
		const uint16_t convoys = s.convoy_count();
		auto fits = [&](const ShipMemory& m) {
			const uint16_t state = m.u16(0x134);
			const bool in_mode = mode == 0 ? state == 0xF : mode == 1 ? state <= 3 : mode > 1 && (state == 0xF || state <= 3);
			return m.s32(0x18) > 0 && in_mode && m.u16(0x40) > 0;
		};
		const uint16_t first = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		uint32_t out = 0xFFFFFFFFu;
		uint16_t count = 0;
		for (uint16_t id = first; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			if (m.u16(0x8) >= convoys && fits(m)) {
				++count;
			}
		}
		if (count != 0) {
			const uint32_t mixed = g.u32(global::kWorldTick) + g.u16(0x6DD744) +
				(s.towns.empty() ? 0u : uint32_t(s.towns[0].memory.s32(0x2D4)));
			uint16_t pick = uint16_t(mixed % count);
			uint32_t id = first;
			while (id < ships && id < s.ships.size()) {
				const ShipMemory& m = s.ships[id].memory;
				if (m.u16(0x8) > convoys && fits(m)) {
					if (pick == 0) {
						break;
					}
					--pick;
				}
				id = m.u16(0x4);
			}
			out = id;
		}
		r.var(2) = out;
		return Step::Next;
	}
	case 0x01:  // 0x4EEA22: b ← the merchant a's money ([+0x0]). (Past them: the game reads past the array.)
	case 0x2D: {  // 0x4F06C1: b ← his [+0x46C].
		const uint32_t m = r.var(1);
		r.var(2) = m < r.save.merchants.size() ? r.save.merchants[m].memory.u32(op == 0x01 ? 0x0 : 0x46C) : 0;
		return Step::Next;
	}
	case 0x31: {
		// 0x4F0816: b ← the merchant a's [+0x17] (s8) held between −20 and 20 (@fn 0x4F36C0). (Past them: read on.)
		const uint32_t m = r.var(1);
		const int32_t v = m < r.save.merchants.size() ? int8_t(r.save.merchants[m].memory.u8(0x17)) : 0;
		r.var(2) = uint32_t(v > 20 ? 20 : v < -20 ? -20 : v);
		return Step::Next;
	}
	case 0x34: {  // 0x4F0A27: b ← the town a's residents ([+0x2D4]). (Past the towns: the game reads on.)
		const uint32_t town = r.var(1);
		r.var(2) = town < r.save.towns.size() ? r.save.towns[town].memory.u32(0x2D4) : 0;
		return Step::Next;
	}
	case 0x03: {
		// 0x4EEAAB: c ← how many of the merchant a's ships (from his [+0xE] by [+0x4], below the ships' count) are of
		// the type b ([+0xE]; above 3, all of them), as a byte. (Past them: the game reads past the array.)
		SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		uint8_t n = 0;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const int32_t type = int32_t(r.var(2));
			if (type > 3 || uint32_t(type) == s.ships[id].memory.u8(0xE)) {
				++n;
			}
		}
		r.var(3) = n;
		return Step::Next;
	}
	case 0x33: {
		// 0x4F098E: b ← −1, then the first of the merchant a's ships (from his [+0xE] by [+0x4], below the ships' count)
		// that can lead a convoy (0x519C40). (Past them: the game reads past the array.)
		SaveGame& s = r.save;
		r.var(2) = 0xFFFFFFFFu;
		const uint32_t who = r.var(1);
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			if (tick::ship_ai_detail::fn_519c40(s, id)) {
				r.var(2) = id;
				break;
			}
		}
		return Step::Next;
	}
	case 0x2B: {
		// 0x4F028D: as 0x6E without the type's check: of the merchant a's ships in the town b (a byte) in a state below
		// 4 without the bit 1 of [+0x136], the one with the most room (0x5182B0, unsigned): c ← it, d ← its room / 2000;
		// c −1 and d 0 if none.
		SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		const uint8_t town = uint8_t(r.var(2));
		r.var(3) = 0xFFFFFFFFu;
		r.var(4) = 0;
		uint32_t best = 0;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			SavedShip& sh = s.ships[id];
			if (sh.memory.u8(0x39) != town || sh.memory.u16(0x134) >= 4 || (sh.memory.u8(0x136) & 1)) {
				continue;
			}
			if (uint32_t(recalculate_cargo(sh)) > best) {
				best = uint32_t(recalculate_cargo(sh));
				r.var(3) = id;
				r.var(4) = best / 2000;
			}
		}
		return Step::Next;
	}
	case 0x5B: {
		// 0x4F1F62: b ← the town nearest to the ship a (a u16) by sea (0x448610 on the navigation, *0x6CBDC8), a byte.
		// (A ship past them: the game reads past the array.)
		SaveGame& s = r.save;
		const uint16_t ship = uint16_t(r.var(1));
		const Sailing* sailing = tick::event_sailing();
		r.var(2) = sailing && ship < s.ships.size() ? fn_448610(s, sailing->nav(), ship) & 0xFF : 0;
		return Step::Next;
	}
	case 0x5C: {
		// 0x4F1FB3: d ← 0, then through the chronicle (from [0x6DD738] by [+0x6], below the mailbox's count) while its
		// letters' dates (0x531260) aren't before c (signed): 1 at a letter 0x3A with [+0x5] b and [+0xF] a, or 0x39
		// with [+0x5] b and [+0xD] a.
		SaveGame& s = r.save;
		r.var(4) = 0;
		const uint16_t count = s.globals.u16(kMailCount);
		uint32_t at = s.globals.u16(kMailChronicle);
		for (uint32_t guard = 0; at < count && at < s.mail.size() && guard < 0x10000; ++guard) {
			const GameMemory<0x10>& m = s.mail[at];
			const uint32_t date = fn_531260(m.u8(0), uint8_t(m.u8(1) & 0x7F), m.u16(2));
			if (int32_t(r.var(3)) > int32_t(date)) {
				break;
			}
			if (m.u8(4) == 0x3A && m.u8(5) == r.var(2)) {
				if (m.u8(0xF) == r.var(1)) {
					r.var(4) = 1;
					break;
				}
			} else if (m.u8(4) == 0x39 && m.u8(5) == r.var(2) && m.u8(0xD) == r.var(1)) {
				r.var(4) = 1;
				break;
			}
			at = m.u16(6);
		}
		return Step::Next;
	}
	case 0x5D:
		// 0x4F20E6: the ship a sold to the merchant b for c (0x509250 with c as both prices and the town 0xFF; its
		// branches for a ship in a convoy or at sea without a town aren't rewritten: the roadmap, section 2).
		tick::events_mayor_detail::fn_509250(r.save, tick::event_sailing(), r.var(1), r.var(2), int32_t(r.var(3)),
			int32_t(r.var(3)), 0xFF);
		return Step::Next;
	case 0x60: {  // 0x4F24E3: b ← the town a's [+0x6F1] (its mayor). (Past the towns: the game reads on.)
		const uint32_t town = r.var(1);
		r.var(2) = town < r.save.towns.size() ? r.save.towns[town].memory.u8(0x6F1) : 0;
		return Step::Next;
	}
	case 0x5E:
	case 0x5F:
	case 0x63: {
		// The buildings of the merchant's office in a town (0x5308A0; its list [+0x2CE] by the records' [+0x4], below
		// the town's [+0x776]: 0x51F1F0) of a type ([+0x3]):
		// - 0x5E (0x4F212B): d ← how many, for the merchant a in the town b and the type c (no office: none);
		// - 0x5F (0x4F2216): with e above 0, up to e of them of the merchant a in the town c (his office made if he has
		//   none: 0x5308A0 with 1) and the type d sold to the merchant b (a byte) for f (0x5256F0, f as both prices);
		// - 0x63 (0x4F2363): with c above 0, for up to c of them of the merchant a in the town d and the type b the
		//   operation 0x28 {the town, the merchant, the record's x and y} queued (0x54AA70).
		SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		const uint32_t town = op == 0x5F ? r.var(3) : op == 0x63 ? r.var(4) : r.var(2);
		const uint32_t type = op == 0x5E ? r.var(3) : op == 0x63 ? r.var(2) : r.var(4);
		const uint32_t limit = op == 0x5F ? r.var(5) : op == 0x63 ? r.var(3) : 0;
		if (op == 0x5E) {
			r.var(4) = 0;
		} else if (limit == 0) {
			return Step::Next;
		}
		const int office = op == 0x5F ? tick::events_towns_detail::fn_5308a0_create(s, uint16_t(who), uint16_t(town))
									  : tick::facilities_detail::fn_5308a0(s, uint16_t(who), uint16_t(town));
		if (office < 0 || size_t(office) >= s.offices.size() || town >= s.towns.size()) {
			return Step::Next;
		}
		const SavedTown& st = s.towns[town];
		uint32_t done = 0;
		uint16_t at = s.offices[size_t(office)].memory.u16(0x2CE);
		while (at < st.memory.u16(0x776) && at < st.records.size()) {
			const BuildingRecord rec = st.records[at];
			const uint16_t next = rec.next;
			if (rec.type == type) {
				if (op == 0x5E) {
					++r.var(4);
				} else if (op == 0x5F) {
					tick::events_mayor_detail::fn_5256f0(s, int(town), at, uint8_t(r.var(2)), int32_t(r.var(6)),
						int32_t(r.var(6)));
					if (++done == limit) {
						break;
					}
				} else {
					const uint32_t op28[5] = {0x28, town, who, rec.x, rec.y};
					uint8_t bytes[0x14];
					std::memcpy(bytes, op28, sizeof(bytes));
					tick::enqueue_operation(s, bytes, sizeof(bytes));
					if (++done == limit) {
						break;
					}
				}
			}
			at = next;
		}
		return Step::Next;
	}
	case 0x62: {
		// 0x4F2565: c ← the town b's stock of the ware a ([+0x4 + 4 · a]) in loads (/ 2000) or barrels (/ 200,
		// 0x672C14), signed. (A town or ware past theirs: the game reads past them.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		const uint32_t ware = r.var(1);
		const uint32_t town = r.var(2);
		r.var(3) = town < r.save.towns.size() && ware < uint32_t(kWareCount)
			? uint32_t(r.save.towns[town].memory.s32(4 + 4 * ware) / (kBarrels[ware] ? 200 : 2000))
			: 0;
		return Step::Next;
	}
	case 0x64: {
		// 0x4F25E8: the AI merchants' ships (merchants with a kind but not the bits 6; from his [+0xE] by [+0x4], below
		// the ships' count) get the bit 0x20 of [+0x136], spread by a step of ((100 − v) << 16) / 100 (signed) added
		// up over all of them: set where the sum passes 0x10000 (then kept below it), cleared elsewhere.
		SaveGame& s = r.save;
		const int32_t step = int32_t(uint32_t(100 - int32_t(r.var(1))) << 16) / 100;
		uint32_t sum = 0;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		for (uint8_t m = 0; m < s.globals.u16(global::kWorldMerchantCount) && m < s.merchants.size(); ++m) {
			const uint16_t kind = s.merchants[m].memory.u16(0x8);
			if (kind == 0 || (kind & 6)) {
				continue;
			}
			for (uint16_t id = s.merchants[m].first_ship(); id < ships && id < s.ships.size();
				 id = s.ships[id].memory.u16(0x4)) {
				uint8_t& f = s.ships[id].memory.u8(0x136);
				sum += uint32_t(step);
				if (sum >= 0x10000) {
					f |= 0x20;
					sum &= 0xFFFF;
				} else {
					f &= 0xDF;
				}
			}
			if (m == 0xFF) {
				break;  // (The game's byte counter wraps: past 255 merchants it starts again.)
			}
		}
		return Step::Next;
	}
	case 0x65: {
		// 0x4F26C0: b ← the town whose name (the table 0x6DDA00, from the last town) is the name a of the towns' file
		// (the names object's [+0x0], 0x5136A0; a below 40), a byte; −1 when none or past the towns' count.
		// GAME BUG: the table 0x6DDA00 goes by town number and 0x5136A0 walks it by town index: k below the towns'
		// count gives the index k (another town unless its number is k), k past it −1, and 0x34 then reads the town −1
		// past the array (the campaign 3's missions 301..303). Fixed (the user's word, 21-11-2026): the town whose
		// number ([+0x18 + index] of the world) is k.
		const SaveGame& s = r.save;
		const uint32_t k = r.var(1);
		uint8_t found = 0xFF;
		if (k < 0x28 && k < s.opaque.town_names.size()) {
			for (uint32_t t = s.globals.u32(global::kWorldTownCount); t > 0; --t) {
				const bool same = fix_game_bugs() ? s.globals.u8(global::kWorld + 0x18 + (t - 1)) == k
												  : t - 1 < s.opaque.town_name_table.size() &&
														s.opaque.town_name_table[t - 1] == s.opaque.town_names[k];
				if (same) {
					found = uint8_t(t - 1);
					break;
				}
			}
		}
		r.var(2) = found < s.globals.u32(global::kWorldTownCount) ? found : 0xFFFFFFFFu;
		return Step::Next;
	}
	case 0x66: {
		// 0x4F272E: b ← −1, then the first ship (by index) whose [+0x42] (its captain) is a (a u16) in the state 0x12 (a
		// pirate alone at sea).
		SaveGame& s = r.save;
		r.var(2) = 0xFFFFFFFFu;
		const uint16_t captain = uint16_t(r.var(1));
		for (uint16_t i = 0; i < s.globals.u16(global::kShipCount) && i < s.ships.size(); ++i) {
			if (s.ships[i].memory.u16(0x42) == captain && s.ships[i].memory.u16(0x134) == 0x12) {
				r.var(2) = i;
				break;
			}
		}
		return Step::Next;
	}
	case 0x67: {
		// 0x4F27BE: e ← a ship of the type b (a u16; 0x50E000 may make it a crayer, in its own copy) and the strength c
		// given to the merchant a (a byte) in the town d (a byte) modulo the towns' count (unsigned), its index.
		SaveGame& s = r.save;
		uint16_t type = uint16_t(r.var(2));
		const uint32_t towns = s.globals.u32(global::kWorldTownCount);
		const uint32_t town = towns ? (r.var(4) & 0xFF) % towns : 0;  // (No towns: the game divides by 0.)
		r.var(5) = tick::events_towns_detail::fn_50e000(s, type, r.var(3), town, r.var(1) & 0xFF);
		return Step::Next;
	}
	case 0x70: {
		// 0x4F0C74: as 0x36, but the first pass counts every ship of the merchant a with hull, sailors and the mode c's
		// state, and the second looks at the guide's ship ([+0x10] of its convoy) for one in a convoy (below the count).
		SaveGame& s = r.save;
		const GlobalMemory& g = s.globals;
		const uint32_t who = r.var(1);
		const int32_t mode = int32_t(r.var(3));
		const uint16_t ships = g.u16(global::kShipCount);
		const uint16_t convoys = s.convoy_count();
		auto fits = [&](const ShipMemory& m) {
			const uint16_t state = m.u16(0x134);
			const bool in_mode = mode == 0 ? state == 0xF : mode == 1 ? state <= 3 : mode > 1 && (state == 0xF || state <= 3);
			return m.s32(0x18) > 0 && in_mode && m.u16(0x40) > 0;
		};
		const uint16_t first = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		uint32_t out = 0xFFFFFFFFu;
		uint16_t count = 0;
		for (uint16_t id = first; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			if (fits(s.ships[id].memory)) {
				++count;
			}
		}
		if (count != 0) {
			const uint32_t mixed = g.u32(global::kWorldTick) + g.u16(0x6DD744) +
				(s.towns.empty() ? 0u : uint32_t(s.towns[0].memory.s32(0x2D4)));
			uint16_t pick = uint16_t(mixed % count);
			uint32_t id = first;
			while (id < ships && id < s.ships.size()) {
				const ShipMemory* m = &s.ships[id].memory;
				const uint16_t convoy = m->u16(0x8);
				if (convoy < convoys && convoy < s.convoys.size()) {
					const uint16_t guide = s.convoys[convoy].u16(0x10);
					m = guide < s.ships.size() ? &s.ships[guide].memory : m;
				}
				if (fits(*m)) {
					if (pick == 0) {
						break;
					}
					--pick;
				}
				id = s.ships[id].memory.u16(0x4);
			}
			out = id;
		}
		r.var(2) = out;
		return Step::Next;
	}
	case 0x72: {
		// 0x4EF062: b ← the first of the merchant a's ships (from his [+0xE] by [+0x4], below the ships' count) not in
		// the state 0x14 — passing over those in a convoy whose [+0x38] is below 3 — or the list's end ([+0x4], a u16).
		SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint32_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		while (id < ships && id < s.ships.size()) {
			const ShipMemory& m = s.ships[id].memory;
			const uint16_t convoy = m.u16(0x8);
			const bool skipped = convoy < s.convoy_count() && convoy < s.convoys.size() && s.convoys[convoy].u16(0x38) < 3;
			if (!skipped && m.u16(0x134) != 0x14) {
				break;
			}
			id = m.u16(0x4);
		}
		r.var(2) = id;
		return Step::Next;
	}
	case 0xE6: {
		// 0x4F2C3E: the town a's (a byte, below the towns' count) four u16 [+0x300..+0x306] ← b (a u16).
		SaveGame& s = r.save;
		const uint8_t town = uint8_t(r.var(1));
		if (town < s.globals.u32(global::kWorldTownCount) && town < s.towns.size()) {
			for (uint32_t k = 0; k < 4; ++k) {
				s.towns[town].memory.u16(0x300 + 2 * k) = uint16_t(r.var(2));
			}
		}
		return Step::Next;
	}
	case 0xFB: {
		// 0x4ED2A7: a new event (0x4D8CF0 at now + 1, the queue's [+0x4] 0 meanwhile) of the kind 9 (a harvest's
		// letters, 0x4E2824 in events_towns.cpp) with [+0x8] 0, [+0xC] b, [+0x10] a (a u16), [+0x12] 0, [+0x14] 0.
		SaveGame& s = r.save;
		GlobalMemory& g = s.globals;
		g.u32(0x6DD740) = 0;
		const uint16_t made = tick::events_detail::fn_4d8cf0(s, g.u32(global::kWorldTick) + 1);
		g.u32(0x6DD740) = 1;
		GameMemory<0x18>& e = s.events[made];
		e.u16(0x6) = 9;
		e.u32(0x8) = 0;
		e.u16(0x10) = uint16_t(r.var(1));
		e.u32(0xC) = r.var(2);
		e.u16(0x12) = 0;
		e.u8(0x14) = 0;
		return Step::Next;
	}
	case 0xEF:
		// 0x4EE25C: a window to the player (*0x6CC7E8: 0x469380, 0x469AF0 with 0x19 and the player, or 0x1A and the
		// merchants' count, by the variable a; the strings empty): the interface's (SaveGame::event_windows), nothing in
		// the world.
		if (r.var(1) != 0) {
			open_event_window(r.save, 0x19, uint16_t(r.save.globals.u32(global::kPlayer)), 0, std::string(), std::string());
		} else {
			open_event_window(r.save, 0x1A, r.save.globals.u16(global::kWorldMerchantCount), 0, std::string(), std::string());
		}
		return Step::Next;
	case 0xE5:
		// 0x4EE698: unless the session's state ([0x6DF31C]) is set, for the town v (a byte, below the towns' count) the
		// fires of 0x525B90 with the keys 0x53, 0x5F, 0x6B, 0x77, 0x83 and 0x8F, each one found queued (0x7D, v in its
		// [+0xE]).
		if (r.save.globals.u32(0x6DF31C) == 0 && uint8_t(r.var(1)) < r.save.globals.u32(global::kWorldTownCount)) {
			for (uint32_t key = 0x53; key < 0x9B; key += 0xC) {
				queue_fire(r.save, uint8_t(r.var(1)), uint8_t(r.var(1)), key);
			}
		}
		return Step::Next;
	case 0xED: {
		// 0x4EE567: unless the session's state is set, a fire (0x7D, the variable v's low byte in its [+0xE]; 0x525B90
		// with −1) in the town numbered as the operand byte itself — not the variable's value: it looks like a game bug
		// (the roadmap's list) — when that town hasn't the bit 0x8000 of its [+0x2C8]. (Past the towns: the game reads
		// on.)
		// Fixed behind fix_game_bugs (the user's word, 21-11-2026): the town by the variable's value, as 0xE5 has it.
		const uint8_t town = fix_game_bugs() ? uint8_t(r.var(1)) : r.b(1);
		if (r.save.globals.u32(0x6DF31C) == 0 && town < r.save.towns.size() &&
			!(r.save.towns[town].memory.u32(0x2C8) & 0x8000)) {
			queue_fire(r.save, town, uint8_t(r.var(1)), 0xFFFFFFFFu);
		}
		return Step::Next;
	}
	case 0xEC: {
		// 0x4EE7D0: unless the session's state is set, a plague in the town v (a byte) without the bit 8 of its [+0x2C8]:
		// the operation 0x7C (0x536642) {[+0x4..+0x7] four of (rand() & 0x1F) + 0x31, [+0x8] now + ((rand() % 10 + r +
		// k · 10) << 8) with r = (rand() & 3) + 1 drawn first and k one for [+0x790] · 100 below [+0x792] · 75 and one
		// more for ([+0x771] + [+0x773]) · 50000 below the residents · 8, [+0xC] 0, [+0xE] the residents / 40, [+0x10]
		// the world's [+0x4] + r, [+0x12] v} queued. (Past the towns: the game reads on.)
		SaveGame& s = r.save;
		const uint8_t town = uint8_t(r.var(1));
		if (s.globals.u32(0x6DF31C) != 0 || town >= s.towns.size() || (s.towns[town].memory.u32(0x2C8) & 8)) {
			return Step::Next;
		}
		const TownMemory& t = s.towns[town].memory;
		const int32_t residents = t.s32(0x2D4);
		uint32_t k = int32_t(uint32_t(t.u16(0x790)) * 100u) < int32_t(uint32_t(t.u16(0x792)) * 75u) ? 1 : 0;
		if (int32_t((uint32_t(t.u8(0x771)) + t.u8(0x773)) * 50000u) < int32_t(uint32_t(residents) * 8u)) {
			++k;
		}
		const uint32_t first = (tick::game_rand(s) & 3) + 1;
		uint8_t op[0x14] = {0x7C};
		const uint16_t day = uint16_t(s.globals.u32(0x6DE4A4) + first);
		std::memcpy(op + 0x10, &day, 2);
		const uint32_t when = s.globals.u32(global::kWorldTick) +
			((uint32_t(int32_t(tick::game_rand(s)) % 10) + first + k * 10) << 8);
		std::memcpy(op + 8, &when, 4);
		for (uint32_t i = 0; i < 4; ++i) {
			op[4 + i] = uint8_t((tick::game_rand(s) & 0x1F) + 0x31);
		}
		const uint16_t share = uint16_t(residents / 40);
		std::memcpy(op + 0xE, &share, 2);
		op[0x12] = town;
		tick::enqueue_operation(s, op, sizeof(op));
		return Step::Next;
	}
	// The ones no file of the game uses.
	case 0x02:  // 0x4EEA6E: v ← the days since the world's [+0xC] (@fn 0x4F3850) (now >> 8 less it).
		r.var(1) = (r.save.globals.u32(global::kWorldTick) >> 8) - r.save.globals.u32(global::kWorld + 0xC);
		return Step::Next;
	case 0x0F: {
		// 0x4EEF59: v ← how many ships the five pirates' convoys have (0x506290: each pirate object's [+0xC] by the
		// ships' [+0x4], below the ships' count), a u16.
		const SaveGame& s = r.save;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t n = 0;
		for (const auto& pirate : s.pirates) {
			if (!pirate) {
				continue;
			}
			for (uint32_t id = pirate->u16(0xC), guard = 0; id < ships && id < s.ships.size() && guard < 0x10000; ++guard) {
				++n;
				id = s.ships[id].memory.u16(0x4);
			}
		}
		r.var(1) = n;
		return Step::Next;
	}
	case 0x10: {
		// 0x4EEF8A: b ← the first of the merchant a's ships (from his [+0xE] by [+0x4]) whose firepower ([+0x120]) is
		// above (unsigned) the mean firepower of every merchant's armed ships (0x515750 with the ship 0xFFFF: the mean
		// alone, signed), else the best armed (signed, from 0; the capacity [+0x10] breaks ties), else his first ship;
		// 0xFFFF for the ships' count.
		SaveGame& s = r.save;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		int32_t sum = 0;
		int32_t counted = 0;
		for (uint32_t m = s.globals.u16(global::kWorldMerchantCount); m > 0;) {
			--m;
			if (m >= s.merchants.size()) {
				continue;
			}
			for (int32_t id = s.merchants[m].first_ship(); id < int32_t(ships) && size_t(id) < s.ships.size();
				 id = s.ships[size_t(id)].memory.u16(0x4)) {
				const int32_t f = s.ships[size_t(id)].memory.s32(0x120);
				if (f > 0) {
					sum = int32_t(uint32_t(sum) + uint32_t(f));
					++counted;
				}
			}
		}
		const uint32_t mean = counted > 0 ? uint32_t(sum / counted) : 0;
		const uint32_t who = r.var(1);
		uint32_t pick = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		int32_t best = 0;
		int32_t capacity = 0;
		for (uint32_t id = pick; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			const int32_t f = m.s32(0x120);
			if (uint32_t(f) > mean) {
				pick = id;
				break;
			}
			if (best < f) {
				best = f;
				pick = id;
			} else if (best == f && capacity < m.s32(0x10)) {
				capacity = m.s32(0x10);
				pick = id;
			}
		}
		r.var(2) = uint16_t(pick) == ships ? 0xFFFF : uint16_t(pick);
		return Step::Next;
	}
	case 0x13:  // 0x4EF1AF: b ← the merchant a's sex byte ([+0x1A]). (Past them: the game reads on.)
	case 0x14: {  // 0x4EF1FD: b ← his title (0x4F9430), a byte.
		const uint32_t m = r.var(1);
		r.var(2) = m >= r.save.merchants.size() ? 0
			: op == 0x13 ? r.save.merchants[m].memory.u8(0x1A)
						 : tick::merchants_detail::fn_4f9430(r.save, int(m));
		return Step::Next;
	}
	case 0x16: {
		// 0x4EF2B6: b ← the event a's [+0x8] (a u16; @fn 0x4D8DB0 takes up to the events' count itself: one past them).
		// (Past that: the game reads through a null pointer.)
		const uint32_t k = r.var(1);
		r.var(2) = k < r.save.events.size() ? r.save.events[k].u16(0x8) : 0;
		return Step::Next;
	}
	case 0x25: {
		// 0x4EF70C: b ← for the merchant a below the count (signed; else 0) whether his chain (at most the mailbox's
		// count of steps) has a treasure map's letter, 0x45 or 0x46 (@fn 0x4D7720).
		SaveGame& s = r.save;
		const int32_t who = int32_t(r.var(1));
		uint32_t has = 0;
		if (who < int32_t(s.globals.u16(global::kWorldMerchantCount)) && who >= 0 && size_t(who) < s.merchants.size()) {
			const uint16_t count = s.globals.u16(kMailCount);
			uint32_t at = s.merchants[size_t(who)].memory.u16(0xA);
			for (int32_t left = count; at < count && at < s.mail.size() && left > 0; --left) {
				const uint8_t type = s.mail[at].u8(4);
				if (type == 0x45 || type == 0x46) {
					has = 1;
					break;
				}
				at = s.mail[at].u16(6);
			}
		}
		r.var(2) = has;
		return Step::Next;
	}
	case 0x4A: {
		// 0x4F1987: b ← whether a human merchant (kind 0) has in his chain (by [+0x6], below the mailbox's count) a
		// tavern's mission letter 0x71 for a (its [+0x5], a u16 against the byte) whose record's [+0x4] is after now
		// (0x4D7900).
		SaveGame& s = r.save;
		r.var(2) = 0;
		const uint16_t key = uint16_t(r.var(1));
		const uint16_t count = s.globals.u16(kMailCount);
		const uint32_t now = s.globals.u32(global::kWorldTick);
		for (uint16_t m = 0; m < s.globals.u16(global::kWorldMerchantCount) && m < s.merchants.size(); ++m) {
			if (s.merchants[m].memory.u16(0x8) != 0) {
				continue;
			}
			for (uint32_t at = s.merchants[m].memory.u16(0xA), guard = 0; at < count && at < s.mail.size() && guard < 0x10000;
				 ++guard) {
				const GameMemory<0x10>& e = s.mail[at];
				const bool record = at < s.mail_records.size() && s.mail_records[at];
				if (e.u8(4) == 0x71 && e.u8(5) == key && record && s.mail_records[at]->u32(4) > now) {
					r.var(2) = 1;
					return Step::Next;
				}
				at = e.u16(6);
			}
		}
		return Step::Next;
	}
	case 0x52: {
		// 0x4F1E38: c ← what the town a (a byte) and its offices use of the ware b (a byte) in a week: its [+0x310 + 4 ·
		// b] and [+0x64 + 4 · b] and each office's (from its [+0x784] by [+0x2CA]) [+0x64 + 4 · b], · 7, in loads (/ 2000)
		// or barrels (/ 200, 0x672C14), signed. (A town or ware past theirs: the game reads past them.)
		static constexpr uint8_t kBarrels[kWareCount] = {0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 1};
		const SaveGame& s = r.save;
		const uint8_t town = uint8_t(r.var(1));
		const uint8_t ware = uint8_t(r.var(2));
		if (town >= s.towns.size() || ware >= kWareCount) {
			r.var(3) = 0;
			return Step::Next;
		}
		const TownMemory& t = s.towns[town].memory;
		uint32_t used = t.u32(0x310 + 4 * ware) + t.u32(0x64 + 4 * ware);
		const uint16_t offices = s.globals.u16(global::kWorldOfficeCount);
		for (uint32_t i = t.u16(0x784); i < offices && i < s.offices.size(); i = s.offices[i].memory.u16(0x2CA)) {
			used += s.offices[i].memory.u32(0x64 + 4 * ware);
		}
		r.var(3) = uint32_t(int32_t(used * 7) / (kBarrels[ware] ? 200 : 2000));
		return Step::Next;
	}
	case 0x55: {
		// 0x4EFE91: as 0x6D without the type's check or the merchant's: c ← the merchant a's ship in the town b (a byte)
		// in a state below 4 without the bit 1 of [+0x136] with the most firepower (signed, above −1); −1 if none.
		SaveGame& s = r.save;
		r.var(3) = 0xFFFFFFFFu;
		const uint32_t who = r.var(1);
		const uint8_t town = uint8_t(r.var(2));
		int32_t best = -1;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			if (m.u8(0x39) == town && m.u16(0x134) < 4 && !(m.u8(0x136) & 1) && m.s32(0x120) > best) {
				best = m.s32(0x120);
				r.var(3) = id;
			}
		}
		return Step::Next;
	}
	case 0x71: {  // 0x4ED018: v ← how many towns have a speciality ([+0x82C] below 20: 0x4F37D0).
		const SaveGame& s = r.save;
		uint32_t n = 0;
		for (uint32_t t = 0; t < s.globals.u32(global::kWorldTownCount) && t < s.towns.size(); ++t) {
			n += s.towns[t].memory.u8(0x82C) < 0x14 ? 1 : 0;
		}
		r.var(1) = n;
		return Step::Next;
	}
	case 0x73: {  // 0x4EEC65: b ← whether the merchant a's [+0x31] is a town (below the count). (Past them: read on.)
		const uint32_t m = r.var(1);
		r.var(2) = m < r.save.merchants.size() && r.save.merchants[m].memory.u8(0x31) < r.save.globals.u32(global::kWorldTownCount)
			? 1 : 0;
		return Step::Next;
	}
	case 0xE4:  // 0x4ED00A: the towns' specialities drawn again (0x4DC800 on the events' queue).
		tick::events_towns_detail::fn_4dc800(r.save);
		return Step::Next;
	case 0xEA: {
		// 0x4EE9DB: the ship v (a u16 below the ships' count) in a town but the town 0 (its [+0x39] not 0) sinks: its
		// hull ([+0x18]) 0 and its hold again (0x5182B0).
		SaveGame& s = r.save;
		const uint16_t ship = uint16_t(r.var(1));
		if (ship < s.globals.u16(global::kShipCount) && ship < s.ships.size() && s.ships[ship].memory.u8(0x39) != 0) {
			s.ships[ship].memory.s32(0x18) = 0;
			recalculate_cargo(s.ships[ship]);
		}
		return Step::Next;
	}
	case 0xF5:
		// 0x4EE012: for the player (the variable a), the game's message window (0x41D9B0 on *0x6CBB10: no buttons, the
		// ratio 0.5) with the text at the program's offset of the u32 at the byte 2: the interface's
		// (SaveGame::player_messages), nothing in the world.
		if (r.var(1) == r.save.globals.u32(global::kPlayer)) {
			open_player_message(r.save, r.text(2));
		}
		return Step::Next;
	case 0x3C: {
		// 0x4F1050: a table of keys and times in the script's own variables: n (the variable b) pairs from the
		// variable number a (the operand itself): the times at a..a+n−1, the keys at a+n..a+2n−1. For the key c and the
		// span d: e ← 0, then for each pair in turn: an empty time (0) is the first free one; a time whose span hasn't
		// ended (d + time above now, unsigned) with the key ends the search (e 0); an ended one with the key gets now
		// (e 1, the end), without it is emptied (it isn't free in this pass). Through without the key: the first free
		// pair gets now and the key (e 1). (Past the variables: the game writes past the buffer.)
		auto at = [&](uint32_t k) -> uint32_t& {
			static uint32_t outside = 0;
			outside = 0;
			return k < r.vars.size() ? r.vars[k] : outside;
		};
		const uint32_t now = r.save.globals.u32(global::kWorldTick);
		const int32_t base = r.b(1);
		const int32_t n = int32_t(r.var(2));
		const uint32_t key = r.var(3);
		r.var(5) = 0;
		const int32_t end = base + n;
		int32_t free = end;
		int32_t i = base;
		for (; i < end; ++i) {
			uint32_t& time = at(uint32_t(i));
			uint32_t& slot = at(uint32_t(i + n));
			if (time == 0) {
				if (i < free) {
					free = i;
				}
				continue;
			}
			if (r.var(4) + time > now) {
				if (slot == key) {
					break;
				}
			} else if (slot == key) {
				time = now;
				r.var(5) = 1;
				break;
			} else {
				time = 0;
			}
		}
		if (i == end && free < end) {
			at(uint32_t(free)) = now;
			at(uint32_t(free + n)) = key;
			r.var(5) = 1;
		}
		return Step::Next;
	}
	case 0x32: {
		// 0x4F086A (its length by its first operand): c ← −1, d ← −1, then the first docked ship (the state 0) of the
		// merchant b (from his [+0xE] by [+0x4], below the ships' count) whose town ([+0x39]) isn't one of the n
		// variables (n the operand byte a) whose numbers follow the instruction (its bytes 5..): c ← its town, d ← it.
		SaveGame& s = r.save;
		r.var(3) = 0xFFFFFFFFu;
		r.var(4) = 0xFFFFFFFFu;
		const uint32_t n = r.b(1);
		const uint32_t who = r.var(2);
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			const ShipMemory& m = s.ships[id].memory;
			if (m.u16(0x134) != 0) {
				continue;
			}
			uint32_t k = 0;
			while (k < n && m.u8(0x39) != r.var(5 + k)) {
				++k;
			}
			if (k == n) {
				r.var(3) = m.u8(0x39);
				r.var(4) = id;
				break;
			}
		}
		return Step::Next;
	}
	case 0x74: {
		// 0x4F051A: d ← −1, then of the merchant a's ships in the town b (a byte) in a state below 4 without the bit 1 of
		// [+0x136] — of a type above 1, unless the town e (a byte) has the bit 1 of [+0x2C8] — with room (0x5182B0,
		// unsigned) above c · 200, the last; but one in a convoy doesn't take the place of one found before it.
		SaveGame& s = r.save;
		const uint32_t who = r.var(1);
		const uint8_t town = uint8_t(r.var(2));
		const uint32_t need = r.var(3) * 200u;
		const uint8_t gate = uint8_t(r.var(5));
		r.var(4) = 0xFFFFFFFFu;
		const uint16_t ships = s.globals.u16(global::kShipCount);
		uint16_t chosen = 0xFFFF;
		uint16_t id = who < s.merchants.size() ? s.merchants[who].first_ship() : 0xFFFF;
		for (; id < ships && id < s.ships.size(); id = s.ships[id].memory.u16(0x4)) {
			SavedShip& sh = s.ships[id];
			const ShipMemory& m = sh.memory;
			if (m.u8(0x39) != town || m.u16(0x134) >= 4 || (m.u8(0x136) & 1)) {
				continue;
			}
			if (m.u8(0xE) >= 2 && gate < s.towns.size() && (s.towns[gate].memory.u32(0x2C8) & 1)) {
				continue;
			}
			if (uint32_t(recalculate_cargo(sh)) <= need) {
				continue;
			}
			const uint16_t pick = chosen < ships && m.u16(0x8) < s.convoy_count() ? chosen : id;
			chosen = pick;
			r.var(4) = pick;
		}
		return Step::Next;
	}
	case 0x68: {
		// 0x4F286E (9 bytes): a letter 0x22 to the merchant c: [+0x5] and [+0xB] d's low byte, [+0x8] a's, [+0x9] b's,
		// [+0xC] e's (| 0x80 for a man, [+0x1A] set), [+0xD] f's, [+0xA] (x + y) >> 1 & 3 with x = g % 3 and y = h % 3
		// (signed), [+0xE] (0xF for a woman) + now % 5 + 0 or 5 when y > x (5 for y above 1), else 5 or 10 (10 for x above
		// 1), [+0xF] 0xE. Then the next section (stepped by the handler, the jump's way).
		SaveGame& s = r.save;
		const uint32_t to = r.var(3);
		const bool man = to < s.merchants.size() && s.merchants[to].memory.u8(0x1A) != 0;
		const int32_t x = int32_t(r.var(7)) % 3;
		const int32_t y = int32_t(r.var(8)) % 3;
		uint8_t extra = y > x ? (y <= 1 ? 0 : 5) : uint8_t((x <= 1 ? 0 : 5) + 5);
		extra = uint8_t(extra + s.globals.u32(global::kWorldTick) % 5);
		Letter letter(0x22);
		letter.entry.u8(0x5) = uint8_t(r.var(4));
		letter.entry.u8(0x8) = uint8_t(r.var(1));
		letter.entry.u8(0x9) = uint8_t(r.var(2));
		letter.entry.u8(0xA) = uint8_t(((x + y) >> 1) & 3);
		letter.entry.u8(0xB) = uint8_t(r.var(4));
		letter.entry.u8(0xC) = uint8_t(uint8_t(r.var(5)) | (man ? 0x80 : 0));
		letter.entry.u8(0xD) = uint8_t(r.var(6));
		letter.entry.u8(0xE) = uint8_t((man ? 0 : 0xF) + extra);
		letter.entry.u8(0xF) = 0xE;
		send_letter(s, int32_t(to), letter);
		return Step::Next;
	}
	default:
		if (has_handler(op)) {
			++g_unwritten[op];
		}
		return Step::End;
	}
}

}  // namespace

const uint32_t* unwritten_mission_ops() {
	return g_unwritten;
}

void fn_53fb00(SaveGame& save, Sailing* sailing, const uint8_t* operation) {
	GlobalMemory& g = save.globals;
	uint16_t target = 0;
	std::memcpy(&target, operation + 4, 2);
	const uint16_t ships = g.u16(global::kShipCount);
	if (target < ships && target < save.ships.size()) {
		const uint16_t state = save.ships[target].memory.u16(0x134);
		if (state != 0xF && state != 0x10) {
			return;
		}
	}
	if (!sailing) {
		return;  // (No navigation: p3vita can't make the pirate; the game always has it.)
	}
	const uint16_t made = sailing->fn_5063c0(target, operation[0xB]);
	ShipMemory* pirate = nullptr;
	if (made < g.u16(global::kShipCount) && made < save.ships.size()) {
		pirate = &save.ships[made].memory;
		const uint16_t captain = pirate->u16(0x42);
		if (captain < g.u16(global::kCaptainCount) && captain < save.captains.size()) {
			save.captains[captain].u8(0x2) = operation[6];
			save.captains[captain].u8(0x3) = operation[7];
		}
		const uint8_t town = operation[0xC];
		if (town < g.u32(global::kWorldTownCount)) {
			// 0x51A820 (on the ship, a town): its [+0x159] that town for a ship of no merchant, else 0xFF.
			pirate->u8(0x159) = pirate->u8(0x0) >= g.u16(global::kWorldMerchantCount) ? town : 0xFF;
		}
		pirate->u8(0x136) = 0x80;
	}
	uint16_t event = 0;
	std::memcpy(&event, operation + 8, 2);
	if (event >= g.u16(0x6DD748) || event >= save.events.size() || save.events[event].u16(0x6) != 0x1B) {
		return;
	}
	const uint8_t var = operation[0xA];
	if (var >= save.events[event].u16(0x12)) {
		return;
	}
	auto script = save.missions.scripts.find(event);
	if (script == save.missions.scripts.end() || var >= script->second.variables.size()) {
		return;
	}
	script->second.variables[var] = pirate
		? ((uint32_t(operation[6]) << 8 | operation[7]) << 16) + pirate->u16(0x42)
		: 0xFFFFFFFEu;
}

namespace {

uint32_t op_u32(const uint8_t* operation, size_t at) {
	uint32_t v = 0;
	std::memcpy(&v, operation + at, 4);
	return v;
}

// The variable `var` of the script of the event `event` (0x4D8DB0's record) if it is a 0x1B with its variables and
// `var` below their count; else null. (The game writes through the event's [+0xC] whatever it is: the callers check
// the type when the game does, and p3vita leaves out what it can't keep.)
uint32_t* script_variable(SaveGame& save, uint32_t event, uint32_t var) {
	if (event >= save.events.size() || save.events[event].u16(0x6) != 0x1B) {
		return nullptr;
	}
	auto script = save.missions.scripts.find(uint16_t(event));
	if (script == save.missions.scripts.end() || var >= script->second.variables.size()) {
		return nullptr;
	}
	return &script->second.variables[var];
}

}  // namespace

void fn_53ec30(SaveGame& save, const uint8_t* operation) {
	GlobalMemory& g = save.globals;
	const uint32_t event = op_u32(operation, 4);
	const uint32_t var = op_u32(operation, 8);
	if (event >= g.u16(0x6DD748) || event >= save.events.size()) {
		return;
	}
	if (save.events[event].u16(0x6) == 0x1B && var <= save.events[event].u16(0x12)) {
		// (The variable [+0x12] itself, one past them, falls in the buffer's room after them: p3vita doesn't keep it.)
		if (uint32_t* v = script_variable(save, event, var)) {
			*v = op_u32(operation, 0xC);
		}
	}
	const uint32_t entry = op_u32(operation, 0x10);
	// (The entry the mailbox's count, one past it, is read past the entries: left out.)
	if (entry < g.u16(kMailCount) && entry < save.mail.size()) {
		const uint8_t type = save.mail[entry].u8(4);
		if (type >= 0x3C && type <= 0x40 && entry < save.mail_records.size() && save.mail_records[entry]) {
			save.mail_records[entry]->u32(4) = 0;
		}
	}
}

void fn_53ca30(SaveGame& save, const uint8_t* operation) {
	GlobalMemory& g = save.globals;
	const uint8_t town = operation[0xC];
	if (town >= g.u32(global::kWorldTownCount)) {
		return;
	}
	uint16_t ship = 0;
	std::memcpy(&ship, operation + 4, 2);
	if (ship >= g.u16(global::kShipCount) || ship >= save.ships.size() ||
		operation[0xD] >= g.u32(global::kWorldTownCount)) {
		// (For an operation 0x53 the town's [+0x83F] would be 0xFF: only 0x54 comes here.)
		if (op_u32(operation, 0) == 0x53) {
			save.towns[town].memory.u8(0x83F) = 0xFF;
		}
		return;
	}
	uint16_t event = 0;
	std::memcpy(&event, operation + 0xE, 2);
	const uint16_t var = remove_letter_44(save, save.ships[ship].memory.u8(0x0), town, event);
	// 0x4D8DB0 gives the event up to the count (one past them: left out); its [+0x12] above the variable, with no
	// check of its type (only a 0x1B is kept here: the letters 0x44 are never made).
	if (event <= g.u16(0x6DD748) && event < save.events.size() && save.events[event].u16(0x12) > var) {
		if (uint32_t* v = script_variable(save, event, var)) {
			*v = ship;
		}
	}
}

void fn_536129(SaveGame& save, const uint8_t* operation) {
	const uint32_t bits = op_u32(operation, 0x10);
	pay_map_letter(save, op_u32(operation, 4), op_u32(operation, 8), op_u32(operation, 0xC), uint16_t(bits >> 5));
	const uint32_t town = bits & 0x1F;
	if (town < save.globals.u32(global::kWorldTownCount)) {
		save.towns[town].memory.u8(0x82C) = 0xFF;
	}
}

void fn_53edf0(SaveGame& save, const uint8_t* operation) {
	GlobalMemory& g = save.globals;
	const uint32_t event = op_u32(operation, 4);
	const uint32_t key = op_u32(operation, 8);
	const uint32_t merchant = op_u32(operation, 0x10);
	bool removed = false;
	if (merchant < g.u16(global::kWorldMerchantCount) && merchant < save.merchants.size()) {
		removed = remove_letter_71(save, save.merchants[merchant].memory.u16(0xA), event, uint8_t(key));
	}
	if (event >= g.u16(0x6DD748) || event >= save.events.size() || !removed ||
		save.events[event].u16(0x6) != 0x1B) {
		return;
	}
	const uint32_t count = save.events[event].u16(0x12);
	if (count > key >> 8) {
		if (uint32_t* v = script_variable(save, event, key >> 8)) {
			if (*v >= g.u16(global::kWorldMerchantCount)) {
				return;
			}
			*v = merchant;
		}
	}
	if (count > (key & 0xFF)) {
		if (uint32_t* v = script_variable(save, event, key & 0xFF)) {
			*v = op_u32(operation, 0xC);
		}
	}
}

uint32_t run_mission_script(SaveGame& save, uint16_t event) {
	GameMemory<0x18>& e = save.events[event];
	MissionData::Script& script = save.missions.scripts[event];
	if (e.u32(8) == 0 || !script.program) {
		// No program (a mission the list doesn't have, or one that couldn't be loaded): the variables go.
		script.variables.clear();
		e.u32(0xC) = 0;
		return 0;
	}
	const MissionProgram program = script.program;  // (kept while it runs, even if the list lets it go)
	Run r{save, event, *program, script.variables};
	const uint32_t now = save.globals.u32(global::kWorldTick);
	uint8_t op = r.b(0);
	// (A tool's trace, P3_MISSION_TRACE set: each instruction as re/emu/sesion47/optrace.py prints the game's.)
	static const bool trace = std::getenv("P3_MISSION_TRACE") != nullptr;
	while (op != 0 && op < 0xFD) {
		if (trace) {
			std::fprintf(stderr, "tick %u event %u mission %u section %u op %#04x", unsigned(now), unsigned(event),
				unsigned(r.e().u16(0x10)), unsigned(r.e().u16(0x14)), unsigned(op));
			for (uint32_t k = 0; k < 12; ++k) {
				std::fprintf(stderr, "%s%02x", k ? "" : " ", r.b(k));
			}
			std::fprintf(stderr, " vars");
			for (size_t k = 0; k < r.vars.size() && k < 24; ++k) {
				std::fprintf(stderr, " %x", r.vars[k]);
			}
			std::fprintf(stderr, "\n");
		}
		const Step next = step(r, op);
		if (next == Step::End) {
			end_script(save, event, script);
			return 0;
		}
		if (next == Step::Next) {
			r.e().u16(0x14) = uint16_t(r.e().u16(0x14) + 1);
		}
		op = r.b(0);
	}
	switch (op) {
	case 0xFD:
		// Wait so many ticks (the variable of its byte 1), then go on at its section (u16 at its byte 2).
		r.e().u32(0) = r.var(1) + now;
		r.e().u16(0x14) = r.w(2);
		return 1;
	case 0x00: {
		// Wait for the tick of its variable; one that has passed (with a day's grace) ends the script.
		const uint32_t tick = r.var(1);
		if (tick - 0x100 < now) {
			end_script(save, event, script);
			return 0;
		}
		r.e().u32(0) = tick;
		r.e().u16(0x14) = uint16_t(r.e().u16(0x14) + 1);
		return 1;
	}
	case 0xFE:
		// Wait so many days, then start again at the section 0.
		r.e().u32(0) = (r.var(1) << 8) + now;
		r.e().u16(0x14) = 0;
		return 1;
	default:  // 0xFF: the end.
		end_script(save, event, script);
		return 0;
	}
}

}  // namespace p3::data::missions_detail
