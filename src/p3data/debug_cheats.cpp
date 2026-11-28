// The developers' debug window's cheats (debug_cheats.hpp), as its handlers in the game.

#include "p3data/debug_cheats.hpp"

#include <cstring>

#include "p3data/hanse_tasks.hpp"
#include "p3data/mail.hpp"
#include "p3data/missions.hpp"
#include "p3data/player_actions.hpp"
#include "p3data/simulation.hpp"
#include "p3data/town_tick/internal.hpp"

namespace p3::data::tick::events_detail {
void fn_526a50(SaveGame& save, uint32_t town, bool keep);  // town_tick/events.cpp: a new captain in the tavern
}  // namespace p3::data::tick::events_detail
namespace p3::data::tick::construction_detail {  // town_tick/construction.cpp
bool fn_4f9c80(const SaveGame& save, int town, uint8_t& x, uint8_t& y, uint32_t type, uint8_t param, bool flag);
bool fn_521900(SaveGame& save, int town, uint8_t owner, uint8_t x, uint8_t y, uint8_t type, uint8_t param);
uint32_t fn_51fab0(SaveGame& save, int town, uint8_t type, bool immediate);
}  // namespace p3::data::tick::construction_detail
namespace p3::data::tick::events_big_detail {  // town_tick/events_big.cpp: where to look for a business's site
void fn_500f50(const SaveGame& save, int office, uint8_t& x, uint8_t& y, int32_t n, uint8_t type);
}  // namespace p3::data::tick::events_big_detail

namespace p3::data {

namespace {

constexpr uint32_t kGameControl = 0x6DF2F0;  // The real-time object: [+0x0] & 0xC a network game.
constexpr uint32_t kTownNumbers = 0x6DE4B8;  // u8 per town: its number in StadtDaten.ini.

// @fn 0x535740: the operation's buffer as the game makes it ({0xFFFFFFFF, 0, 0, 0, 0}); here, then its code.
OperationBytes operation(uint32_t code) {
	OperationBytes op{};
	std::memcpy(op.data(), &code, 4);
	return op;
}

template <typename T>
void put(OperationBytes& op, size_t at, T value) {
	std::memcpy(op.data() + at, &value, sizeof(T));
}

uint32_t town_count(const SaveGame& save) {
	return save.globals.u32(global::kWorldTownCount);
}

}  // namespace

void fn_41ad50(SaveGame& save, const DebugWindowState& w) {
	GlobalMemory& g = save.globals;
	const uint32_t player = g.u32(global::kPlayer);
	if (player >= g.u16(global::kWorldMerchantCount) || w.town >= town_count(save)) {
		return;
	}
	OperationBytes op = operation(0x46);
	put<uint32_t>(op, 4, player);
	put<uint32_t>(op, 8, w.town);
	put<uint32_t>(op, 0xC, 0xCDCDCDCD);
	put<uint32_t>(op, 0x10, 0xBADEAFFE);
	queue_operation(save, op);
	if ((g.u8(kGameControl) & 0xC) == 0 && player < save.merchants.size()) {
		save.merchants[player].memory.u16(0x22) = 1000;
	}
}

void fn_41aeb0(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;
	}
	const SavedTown& t = save.towns[w.town];
	const uint16_t count = t.memory.u16(0x776);
	uint16_t at = t.memory.u16(0x764);
	// 0x51F1F0 gives none past [+0x776] (only the first is checked; the walk stops before it).
	if (at >= count || at >= t.records.size()) {
		return;
	}
	for (;;) {
		const BuildingRecord& r = t.records[at];
		if (r.type >= 0x15 && r.type <= 0x1E) {
			OperationBytes op = operation(0x7D);
			put<uint32_t>(op, 4, save.globals.u32(global::kWorldTick) + 0xA);
			put<uint16_t>(op, 8, 0);
			put<uint16_t>(op, 0xA, 0x14);
			op[0xC] = r.x;
			op[0xD] = r.y;
			op[0xE] = uint8_t(w.town);
			queue_operation(save, op);
			return;
		}
		at = r.next;
		if (at >= count || at >= t.records.size()) {
			return;
		}
	}
}

void fn_41af90(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;
	}
	const GlobalMemory& g = save.globals;
	OperationBytes op = operation(0x7C);
	for (size_t k = 0; k < 4; ++k) {
		op[4 + k] = uint8_t((tick::game_rand(save) & 0x1F) + 0x31);
	}
	put<uint32_t>(op, 8, g.u32(global::kWorldTick) + 0x1E00);
	put<uint16_t>(op, 0xC, 0);
	put<uint16_t>(op, 0xE, uint16_t(save.towns[w.town].memory.s32(0x2D4) / 40));
	put<uint16_t>(op, 0x10, uint16_t(g.u32(global::kWorldDayOfYear) + 1));  // A dword read, its low half kept.
	op[0x12] = uint8_t(w.town);
	queue_operation(save, op);
}

void fn_41b1a0(SaveGame& save, const DebugWindowState& w) {
	if (w.ship >= save.globals.u16(global::kShipCount)) {
		return;
	}
	OperationBytes op = operation(0x82);
	put<uint16_t>(op, 4, w.ship);
	op[6] = 0x2D;
	op[7] = 0x50;
	put<uint16_t>(op, 8, 0xFFFF);
	op[0xA] = 0;
	op[0xB] = 1;
	queue_operation(save, op);
}

void fn_41b230(SaveGame& save, const DebugWindowState& w) {
	OperationBytes op = operation(0x8E);
	put<uint32_t>(op, 4, uint32_t(w.town) % town_count(save));
	put<uint32_t>(op, 8, 0);
	put<uint32_t>(op, 0xC, 0x7F);
	put<uint32_t>(op, 0x10, 0);
	queue_operation(save, op);
}

void fn_41b290(SaveGame& save) {
	const GlobalMemory& g = save.globals;
	const uint32_t towns = town_count(save);
	OperationBytes op = operation(0xAF);
	put<uint32_t>(op, 4, 0);
	put<uint32_t>(op, 8, 0x9A7);
	put<uint32_t>(op, 0xC, 0x400);
	// The lowest number no town has: from the first town again each time one has it.
	uint8_t number = 0;
	for (uint32_t i = 0; i < towns; ++i) {
		if (number == g.u8(kTownNumbers + i)) {
			++number;
			i = uint32_t(-1);
		}
	}
	op[0x10] = number;
	op[0x11] = 0;
	op[0x12] = uint8_t(towns);
	op[0x13] = 0;
	queue_operation(save, op);
}

void fn_41b310(SaveGame& save) {
	OperationBytes op = operation(0x3A);
	op[4] = 0;
	op[5] = 6;
	op[6] = uint8_t(save.globals.u32(global::kPlayer));
	op[7] = 1;
	put<uint16_t>(op, 8, 0x14);
	put<uint16_t>(op, 0xA, 0x1F4);
	const int32_t roll = int32_t(tick::game_rand(save) & 0xFF);
	op[0xE] = 3;
	op[0xF] = 0x4B;
	put<uint16_t>(op, 0xC, uint16_t((roll * 40 / 255 + 40) / 5));
	queue_operation(save, op);
}

void fn_41ae10(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;
	}
	for (size_t k = 0; k < 4; ++k) {
		int16_t& v = save.towns[w.town].memory.s16(0x300 + 2 * k);
		if (v < 60) {
			v = 60;
		}
	}
}

void fn_41ae60(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;
	}
	for (size_t k = 0; k < 4; ++k) {
		int16_t& v = save.towns[w.town].memory.s16(0x300 + 2 * k);
		if (v > -20) {
			v = -20;
		}
	}
}

void fn_41b090(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= save.towns.size()) {
		return;  // (The game writes past the towns; its entry is off then.)
	}
	TownMemory& t = save.towns[w.town].memory;
	for (size_t k = 0; k < 6; ++k) {
		if (t.s32(0x124 + 4 * k) < 80000) {
			t.s32(0x124 + 4 * k) = 80000;
		}
	}
	if (t.u32(0x2BC) < 1000) {
		t.u32(0x2BC) = 1000;
	}
}

void fn_41b0e0(SaveGame& save, const DebugWindowState& w) {
	uint32_t spot = tick::game_rand(save) & 0x7F;
	if (spot > 99) {
		spot -= 100;
	}
	Letter letter(0x45);
	letter.entry.u8(5) = uint8_t(w.town);
	letter.entry.u16(8) = 0;
	letter.entry.u16(0xA) = uint16_t(tick::game_rand(save) & 0x1F);
	uint16_t x = 0;
	uint16_t y = 0;
	treasure_spot(spot, x, y);
	letter.entry.u16(0xC) = x;
	letter.entry.u16(0xE) = y;
	send_letter(save, int32_t(save.globals.u32(global::kPlayer)), letter);
}

void fn_41b3d0(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save)) {
		return;
	}
	tick::events_detail::fn_526a50(save, w.town, false);
}

void fn_41b420(SaveGame& save) {
	const GlobalMemory& g = save.globals;
	Letter letter(0x21);
	const uint32_t towns = town_count(save);
	letter.entry.u8(5) = uint8_t(towns ? tick::game_rand(save) % towns : 0);
	const int32_t first_names = g.u16(0x6DDB70);
	const int32_t r1 = int32_t(tick::game_rand(save));
	letter.entry.u16(8) = uint16_t(first_names ? r1 % first_names : 0);  // (None: the game divides by 0.)
	const int32_t family_names = g.u16(0x6DDB74);
	const int32_t r2 = int32_t(tick::game_rand(save));
	letter.entry.u16(0xA) = uint16_t(family_names ? r2 % family_names : 0);
	letter.entry.u16(0xC) = uint16_t((int32_t(tick::game_rand(save)) % 6 + 3) * 1000);
	letter.entry.u16(0xE) = uint16_t(g.u32(global::kWorldDayOfYear) + 0xE);  // A dword read, its low half kept.
	send_letter(save, int32_t(g.u32(global::kPlayer)), letter);
}

void fn_41b520(SaveGame& save) {
	const uint32_t player = save.globals.u32(global::kPlayer);
	if (player >= save.globals.u16(global::kWorldMerchantCount) || player >= save.merchants.size()) {
		return;
	}
	const uint8_t home = save.merchants[player].memory.u8(0x19);
	OperationBytes op = operation(0x46);
	put<uint32_t>(op, 4, player);
	put<uint32_t>(op, 8, home);
	put<uint32_t>(op, 0xC, 0xCDCDCDCD);
	put<uint32_t>(op, 0x10, 0xBADEAFFE);
	run_operation(save, nullptr, op.data());
	MerchantMemory& m = save.merchants[player].memory;
	m.u16(0x22) = 1000;
	m.u8(0x37) = 0;
	const uint8_t town = m.u8(0x19);
	m.f32(0x120 + 12 * size_t(town)) = m.f32(0x120 + 12 * size_t(town)) + 50.0f;  // fadd of the float 0x66BC84
	m.u32(0x468) = 0xFFFFFFFF;
}

void fn_41b5d0(SaveGame& save) {
	GlobalMemory& g = save.globals;
	const uint32_t player = g.u32(global::kPlayer);
	if (player >= g.u16(global::kWorldMerchantCount) || player >= save.merchants.size()) {
		return;
	}
	g.u8(0x6DE52D) = uint8_t(player);
	MerchantMemory& m = save.merchants[player].memory;
	g.u8(0x6DE52E) = m.u8(0x19);
	m.u8(0x37) |= 1;
}

void fn_41b660(SaveGame& save, const DebugWindowState& w) {
	uint16_t type = 1;
	tick::events_towns_detail::fn_50e000(save, type, 0x50, w.town, save.globals.u32(global::kPlayer));
}

void fn_41bab0(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;
	}
	save.towns[w.town].memory.u32(0x2C8) ^= 0x4000000;
}

void fn_41bb00(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;
	}
	save.towns[w.town].memory.u8(0x9C4) ^= 1;
}

void fn_41bb80(SaveGame& save, const DebugWindowState& w) {
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;  // (The game doesn't check: its entry is off without a town.)
	}
	SavedTown& st = save.towns[w.town];
	TownMemory& t = st.memory;
	if (t.u16(0x766) >= t.u16(0x776)) {
		OperationBytes op = operation(0x23);
		put<uint32_t>(op, 8, w.town);
		const uint8_t level = tick::facilities_detail::fn_5252f0(save, w.town);  // (Asked twice: the same.)
		if (level == 0) {
			put<uint32_t>(op, 4, 1);
		} else if (level == 1) {
			put<uint32_t>(op, 4, 2);
		} else {
			return;
		}
		run_operation(save, nullptr, op.data());
	}
	uint32_t last = 0xFFFF;
	for (;;) {
		const uint16_t piece = t.u16(0x766);
		if (piece >= t.u16(0x776) || piece == last) {
			break;
		}
		last = piece;
		t.u32(0x34) |= 0x1FF;
		t.u32(0x50) |= 0xFFFF;
		t.u32(0x30) |= 0x7FF;
		OperationBytes op = operation(0x24);
		put<uint32_t>(op, 4, w.town);
		put<uint32_t>(op, 8, w.town);
		const uint8_t type = piece < st.records.size() ? st.records[piece].type : 0;  // 0x51F1F0
		put<uint32_t>(op, 0xC, type != 0x36 ? 1 : 0);
		run_operation(save, nullptr, op.data());
	}
	for (uint32_t i = t.u16(0x762); int32_t(i) < int32_t(t.u16(0x776)) && i < st.records.size(); i = st.records[i].next) {
		if (st.records[i].pending > 1) {
			st.records[i].pending = 1;
		}
	}
}

void fn_41bce0(SaveGame& save, const DebugWindowState& w) {
	const GlobalMemory& g = save.globals;
	const uint32_t towns = town_count(save);
	if (w.town >= towns || w.town >= save.towns.size()) {
		return;  // (The game reads past the towns' numbers.)
	}
	const uint8_t number = g.u8(kTownNumbers + w.town);
	uint8_t other_number = 0xFF;
	for (size_t k = 0; k < kRoadPairs; ++k) {
		const std::array<uint8_t, 3> pair = road_pair(k);
		if (pair[0] == number) {
			other_number = pair[1];
			break;
		}
		if (pair[1] == number) {
			other_number = pair[0];
			break;
		}
	}
	if (other_number >= 0x28) {
		return;
	}
	uint8_t other = 0;
	while (g.u8(kTownNumbers + other) != other_number) {
		++other;
		if (other >= towns) {
			return;
		}
	}
	uint8_t x = other;
	uint8_t y = 0;  // The local the game never sets (ZEROED_FRAMES).
	for (const uint32_t town : {uint32_t(w.town), uint32_t(other)}) {
		tick::construction_detail::fn_4f9c80(save, int(town), x, y, 0x27, 0, true);
		if (x == 0xFF) {
			continue;
		}
		tick::construction_detail::fn_521900(save, int(town), 0xFF, x, y, 0x27, 0);
		SavedTown& st = save.towns[town];
		st.memory.u32(0x76C) |= 0x8000;
		const uint16_t head = st.memory.u16(0x762);
		if (head < st.memory.u16(0x776) && head < st.records.size()) {
			st.records[head].pending = 1;
		}
	}
}

void fn_41be70(SaveGame& save, uint32_t mission) {
	GlobalMemory& g = save.globals;
	constexpr uint32_t kHead = 0x6DD73C + 0x8;
	constexpr uint32_t kFree = 0x6DD73C + 0xA;
	constexpr uint32_t kCount = 0x6DD73C + 0xC;
	// The event (0x41BE70's walk and 0x4F3564's, the same one) and the record before it.
	int before = -1;
	uint16_t index = g.u16(kHead);
	while (index < g.u16(kCount) && index < save.events.size() &&
		!(save.events[index].u16(6) == 0x1B && save.events[index].u16(0x10) == mission)) {
		before = index;
		index = save.events[index].u16(4);
	}
	if (index >= g.u16(kCount) || index >= save.events.size()) {
		return;
	}
	const GameMemory<0x18> copy = save.events[index];
	MissionData::Script script;
	if (const auto it = save.missions.scripts.find(index); it != save.missions.scripts.end()) {
		script = it->second;
	}
	// 0x4F3564: out of the list, its variables freed, at the head of the free ones.
	GameMemory<0x18>& e = save.events[index];
	if (before >= 0) {
		save.events[size_t(before)].u16(4) = e.u16(4);
	} else {
		g.u16(kHead) = e.u16(4);
	}
	if (e.u32(0xC) != 0) {
		save.missions.scripts.erase(index);
	}
	e.u16(6) = 0xFFFF;
	e.u16(4) = g.u16(kFree);
	g.u16(kFree) = index;
	// Made again 256 ticks on, as the copy but its link, with a copy of the variables.
	const uint32_t tick = g.u32(global::kWorldTick) + 0x100;
	const uint16_t fresh = tick::events_detail::fn_4d8cf0(save, tick);
	GameMemory<0x18>& n = save.events[fresh];
	const uint16_t link = n.u16(4);
	n = copy;
	n.u16(4) = link;
	n.u32(0) = tick;
	n.u32(0xC) = 1;
	save.missions.scripts[fresh] = script;
}

void fn_41b6d0(SaveGame& save, Sailing* sailing, const DebugWindowState& w) {
	const GlobalMemory& g = save.globals;
	if (w.town >= town_count(save) || w.town >= save.towns.size()) {
		return;  // (The game doesn't check: its entry is off without a town.)
	}
	SavedTown& st = save.towns[w.town];
	const uint16_t office = st.memory.u16(0x784);
	if (office >= g.u16(global::kWorldOfficeCount) || office >= save.offices.size()) {
		return;
	}
	auto run_queue = [&]() {  // 0x546870
		if (sailing) {
			run_queued_operations(save, *sailing);
			return;
		}
		std::vector<std::vector<uint8_t>> ops;
		ops.swap(save.queued_operations);
		for (const std::vector<uint8_t>& op : ops) {
			run_operation(save, nullptr, op.data());
		}
	};
	OperationBytes op = operation(0x22);
	int built = 0;
	for (uint32_t type = 20; type > 3; --type) {
		if (st.memory.u16(0x848 + 16 * type) <= 250) {
			continue;
		}
		++built;
		op[8] = uint8_t(type);
		op[5] = uint8_t(w.town);
		op[4] = save.offices[office].memory.u8(0x2C4);
		op[9] = 0;
		op[6] = uint8_t((tick::game_rand(save) & 0x1F) + st.memory.u8(0x800));
		op[7] = uint8_t((tick::game_rand(save) & 0x1F) + st.memory.u8(0x801));
		const int32_t n = int32_t(tick::game_rand(save) & 3);
		tick::events_big_detail::fn_500f50(save, office, op[6], op[7], n, uint8_t(type));
		const bool flag = (st.memory.u32(0x2C8) & 0x10) != 0;
		if (tick::construction_detail::fn_4f9c80(save, int(w.town), op[6], op[7], type, 0, flag)) {
			run_operation(save, nullptr, op.data());
		}
	}
	if (built <= 0) {
		return;
	}
	// The houses: type, the multiplier of the count, its citizens (0x672A18) and materials (the bricks 0x672AC4,
	// timber 0x672A4C, tools 0x672A88, hemp 0x672B00 of the type).
	struct House {
		uint8_t type;
		int32_t times;
		int32_t citizens;
		uint32_t bricks, timber, tools, hemp;
	};
	static constexpr House kHouses[3] = {
		{0x15, 120, 0x50, 0x32, 0x14, 0x14, 0}, {0x18, 240, 0x8C, 0x28, 0x0A, 0x0A, 0}, {0x1B, 480, 0x118, 0x19, 2, 2, 0}};
	for (const House& h : kHouses) {
		const int32_t want = built * h.times / 7;
		const int32_t n = (want + h.citizens - 1) / h.citizens;
		for (int32_t k = 0; k < n; ++k) {
			TownMemory& t = st.memory;
			t.u32(0x50) += h.bricks * 2000;
			t.u32(0x30) += h.timber * 2000;
			t.u32(0x34) += h.tools * 200;
			t.u32(0x48) += h.hemp * 2000;
			tick::construction_detail::fn_51fab0(save, int(w.town), h.type, false);
			run_queue();
		}
	}
}

bool debug_command_on(const SaveGame& save, uint16_t id, const DebugWindowState& w) {
	const bool local = (save.globals.u8(kGameControl) & 0xC) == 0;
	const bool town = w.town < town_count(save);
	switch (id) {
	case 0x803F:
	case 0x8053:
	case 0x8052:
	case 0x8057:
		return local;
	case 0x8044:
	case 0x8054:
	case 0x8055:
	case 0x8056:
	case 0x8059:
		return local && town;
	case 0x8047:
		return false;
	default:
		return true;
	}
}

}  // namespace p3::data
