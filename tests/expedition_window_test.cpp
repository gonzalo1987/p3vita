// The expedition's window (p3data/expedition_window.hpp) and the sea map's send to its corner (sea_orders.hpp), without
// game data: the window as 0x5B8870 opens it, the map's touch (0x5B92D0, 0x5BAAC0), the destination and goods buttons,
// the gold, the orders, «let's go»'s operations 0x1E and 0x1F (0x5B976A..), the corner's refusals (0x455D0A..) and a
// captain's «yes» to the corner (0x45B2A7, with and without the fixes).

#include <cstdio>
#include <cstring>
#include <utility>

#include "p3data/expedition_window.hpp"
#include "p3data/game_fixes.hpp"
#include "p3data/navigation.hpp"
#include "p3data/sailing.hpp"
#include "p3data/sea_orders.hpp"

using namespace p3::data;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
	if (!condition) {
		std::fprintf(stderr, "FAILED: %s\n", what);
		failures++;
	}
}

uint32_t u32_at(const OperationBytes& op, size_t at) {
	uint32_t v;
	std::memcpy(&v, op.data() + at, 4);
	return v;
}
uint16_t u16_at(const OperationBytes& op, size_t at) {
	uint16_t v;
	std::memcpy(&v, op.data() + at, 2);
	return v;
}

constexpr uint32_t kWorldObjects = 0x6DEFB0;

// Two merchants (the player 1), four ships: 0 and 1 the player's convoy 0 (0 its guide, 1 at a third of its hull), 2 the
// player's alone, 3 the AI's. Three world objects: 0 at the place 0 (248, 22: a town, wares 1, 2 offered and 3, 4
// wanted), 1 at the place 35 (America: an Indian tribe), 2 found tomorrow. The player has found the points 0 (one of
// the first 100, America's: the whole map), 100 and 101, and the centres 0, 1, 2.
SaveGame world() {
	SaveGame save;
	GlobalMemory& g = save.globals;
	g.u16(global::kWorldMerchantCount) = 2;
	g.u16(global::kShipCount) = 4;
	g.u32(global::kPlayer) = 1;
	save.player = 1;
	g.u32(global::kWorldTick) = 1000 << 8;
	g.u16(global::kShips + 0xF6) = 1;  // One convoy.
	save.merchants.resize(2);
	save.merchants[1].memory.s32(0) = 20000;
	save.merchants[1].memory.u32(0x4D8) = 0x1;  // The point 0 (America's: the whole map).
	save.merchants[1].memory.u32(0x4D8 + 4 * 3) = 0x30;  // Points 100 and 101.
	save.merchants[1].memory.u32(0x4D8 + 0x60) = 0x7;
	save.expeditions.assign(130, {200, 70});
	save.ships.resize(4);
	for (uint16_t s = 0; s < 4; ++s) {
		ShipMemory& m = save.ships[s].memory;
		m.u8(0) = s < 3 ? 1 : 0;
		m.u16(0x8) = s < 2 ? 0 : 0xFFFF;
		m.u16(0x6) = s == 0 ? 1 : 0xFFFF;
		m.s32(0x14) = 300;
		m.s32(0x18) = s == 1 ? 100 : 300;
	}
	save.convoys.resize(1);
	save.convoys[0].u8(0) = 1;
	save.convoys[0].u16(0xA) = 0;
	save.convoys[0].u16(0x10) = 0;
	save.convoys[0].u8(0x14) = 2;
	save.convoys[0].s32(0x20) = 1200;
	auto object = [&](uint32_t k, uint8_t place, uint32_t tick, std::array<uint8_t, 4> wares) {
		for (uint32_t i = 0; i < 4; ++i) {
			g.u8(kWorldObjects + 0x2C * k + i) = wares[i];
		}
		g.u8(kWorldObjects + 0x2C * k + 4) = place;
		g.u32(kWorldObjects + 0x2C * k + 8) = tick;
	};
	object(0, 0, 900 << 8, {1, 2, 3, 4});
	object(1, 35, 900 << 8, {5, 6, 7, 8});
	object(2, 1, 1001 << 8, {0, 0, 0, 0});
	for (uint32_t k = 3; k < 15; ++k) {
		object(k, 60, 0, {0, 0, 0, 0});  // Past the table: off the map.
	}
	return save;
}

}  // namespace

int main() {
	SaveGame save = world();
	ExpeditionWindow w = open_expedition_window(save, 0, 1);
	check(!w.mediterranean && w.centres == 7, "the whole map: a point of the first 100 found");
	check(w.centre_x[0] == 248 && w.centre_y[0] == 22 && w.known[0], "a town's centre on the map, shown");
	check(w.known[1] && !w.known[2], "one found tomorrow not shown");
	check(w.centre_x[3] == -1 && !w.known[3], "a place past the table off the map");
	check(w.poor == 1, "one ship under half its hull");
	check(w.most == 21200 && w.gold == 1200, "the gold: the convoy's, at most the convoy's and the merchant's");
	check(w.orders == 1 && w.fresh && !w.goods_open && w.goods[0] && w.goods[1], "opened: trade, both ticks, fresh");
	check(!expedition_can_go(w), "no destination: no «let's go»");

	// The map touched by the town's centre: chosen, the point on it, the ticks shown and set.
	expedition_map_touch(save, w, 246, 25);
	check(w.chosen == 0 && w.point_x == 248 && w.point_y == 22 && w.goods_open && !w.fresh, "a centre touched");
	expedition_toggle_goods(w, 1);
	check(!w.goods[1], "a tick toggled");
	expedition_set_destination(w, 0);
	check(w.destinations[0].x == 248 && w.destinations[0].centre == 0 && w.destinations[0].goods == 1,
		"the first destination: the centre with its ticks' bits");
	check(w.point_x == -1 && w.chosen == 0xFF && !w.goods_open, "then no point nor centre");
	check(expedition_can_go(w) && expedition_goods_enabled(save, w, 0), "«let's go» and its «Goods» on");

	// The Indian tribe: no ticks; a point of the coast.
	expedition_map_touch(save, w, w.centre_x[1] + 3, w.centre_y[1] - 4);
	check(w.chosen == 1 && !w.goods_open, "an Indian tribe: no ticks");
	expedition_set_destination(w, 2);
	check(!expedition_goods_enabled(save, w, 2), "its «Goods» off");
	expedition_map_touch(save, w, 100, 100);
	check(w.chosen == 0xFF && w.point_x == 100, "the coast: no centre, the point where touched");
	expedition_set_destination(w, 1);

	// «Goods» of the first: its ticks, toggled, its bits again.
	expedition_goods_of(w, 0);
	check(w.goods_open && w.goods_of == 0 && w.goods[0] && !w.goods[1] && w.chosen == 0, "the first's goods");
	expedition_toggle_goods(w, 1);
	check(w.destinations[0].goods == 3, "its bits with the tick");

	// The gold and the orders.
	expedition_gold_step(w, 1);
	check(w.gold == 1700, "+500");
	for (int k = 0; k < 50; ++k) {
		expedition_gold_step(w, 1);
	}
	check(w.gold == 21200, "at most the most");
	save.merchants[1].memory.s32(0) = 1000;
	expedition_window_frame(save, w, 1);
	check(w.most == 2200 && w.gold == 2200, "the most again each frame, the gold under it");
	expedition_next_orders(w);
	expedition_next_orders(w);
	check(w.orders == 0, "trade, contracts, explore");

	// «let's go».
	const std::vector<OperationBytes> ops = expedition_go(save, w);
	check(ops.size() == 4, "0x1E and a 0x1F for each of the three destinations");
	check(u32_at(ops[0], 0) == 0x1E && u32_at(ops[0], 4) == 1000 && u16_at(ops[0], 8) == 0 && u16_at(ops[0], 0xA) == 0,
		"0x1E: the gold more than the convoy's, the convoy, the orders");
	check(u32_at(ops[1], 0) == 0x1F && u16_at(ops[1], 4) == 0 && u16_at(ops[1], 6) == 0 && u16_at(ops[1], 8) == 248 &&
			u16_at(ops[1], 0xA) == 22 && ops[1][0xC] == 3,
		"0x1F 0: the centre's place and its goods");
	check(u16_at(ops[2], 6) == 1 && u16_at(ops[2], 8) == 100 && u16_at(ops[2], 0xA) == 100 && ops[2][0xC] == 1,
		"0x1F 1: the coast's point (the whole map's), the ticks as they were");
	check(u16_at(ops[3], 6) == 2, "0x1F 2: the third destination numbered 2");

	// The Mediterranean: the points scaled, the left edge the Atlantic.
	{
		SaveGame med = world();
		med.merchants[1].memory.u32(0x4D8) = 0;  // Only the points 100 and 101: the Mediterranean's map.
		ExpeditionWindow m = open_expedition_window(med, 0, 1);
		check(m.mediterranean && m.centre_x[0] == (248 - 186) * 100 / 53 && m.centre_y[0] == (22 - 16) * 100 / 53,
			"the Mediterranean's map: the centres scaled");
		expedition_map_touch(med, m, 10, 40);
		expedition_set_destination(m, 1);
		expedition_map_touch(med, m, 200, 40);
		expedition_set_destination(m, 3);
		const std::vector<OperationBytes> o = expedition_go(med, m);
		check(o.size() == 3 && u16_at(o[1], 8) == 10 && u16_at(o[1], 0xA) == 53 * 40 / 100 + 16,
			"the left edge: out to the Atlantic");
		check(u16_at(o[2], 8) == 53 * 200 / 100 + 186, "a point scaled back");
		check(expedition_can_go(m), "the second set: «let's go» on");
		ExpeditionWindow only = open_expedition_window(med, 0, 1);
		expedition_clear_point(only);
		expedition_map_touch(med, only, 50, 50);
		expedition_set_destination(only, 2);
		check(!expedition_can_go(only), "the third alone: no «let's go» (the game's test)");
	}

	// The corner.
	check(sea_expedition_corner({0x50, 0x600}) && !sea_expedition_corner({0x50, 0x5CB}), "the corner's edges");
	check(sea_expedition_reply_corner({0x50, 0x600}) && !sea_expedition_reply_corner({0x50, 0x6A0}),
		"the replies' corner: not past 0x694");
	{
		SeaReplies replies;
		SeaCornerSend two = sea_send_corner(save, replies, {0, 2}, 0x28, {0x50, 0x600});
		check(two.refused && two.ops.size() == 2 && u32_at(two.ops[0], 8) == 100000, "two ships: refused, routes cleared");
		SeaCornerSend member = sea_send_corner(save, replies, {1}, 0x28, {0x50, 0x600});
		check(member.refused && member.expedition < 0, "a member, not the guide: refused");
		SeaCornerSend alone = sea_send_corner(save, replies, {2}, 0x28, {0x50, 0x600});
		check(alone.refused, "a ship out of a convoy: refused");
		SeaCornerSend guide = sea_send_corner(save, replies, {0}, 0x28, {0x50, 0x600});
		check(!guide.refused && guide.expedition == 0, "the guide of his own convoy: the window");
		save.convoys[0].u8(0x14) = 0;
		SeaReplies again;
		SeaCornerSend open = sea_send_corner(save, again, {0}, 0x28, {0x50, 0x600});
		check(!open.refused && open.expedition < 0, "a convoy not his alone: nothing");
	}

	// A captain's «yes» to the convoy's group (sea_answer's case 2: a ship of the convoy can't sail; 0x45B2A7): the
	// window when the group's point is in the replies' corner (y 0x5B9..0x694), else the convoy sails to the point; so a
	// point sent below 0x694 (still the send's corner) sails, as the game; with the fixes the send's corner.
	{
		SaveGame answered = world();
		const NavData nav;
		const Sailing sailing(answered, nav, {});
		auto answer = [&](MapPoint p, bool fix) {
			set_fix_game_bugs(fix);
			SeaReplies replies;
			SeaReply g;
			g.ships = {1};
			g.codes = {0};
			g.kind = 2;
			g.key = 0;
			g.point = p;
			replies.groups.push_back(g);
			const std::vector<OperationBytes> ops = sea_answer(answered, sailing, replies, true);
			const bool sails = ops.size() == 1 && u32_at(ops[0], 0) == 0 && u16_at(ops[0], 4) == 0;
			return std::make_pair(replies.expedition, sails);
		};
		check(answer({0x50, 0x600}, false) == std::make_pair(0, false), "in both corners: the window");
		check(answer({0x50, 0x600}, true) == std::make_pair(0, false), "in both corners with the fixes: the window");
		check(answer({0x50, 0x6A0}, false) == std::make_pair(-1, true), "below 0x694: the convoy sails (the game's slip)");
		check(answer({0x50, 0x6A0}, true) == std::make_pair(0, false), "below 0x694 with the fixes: the window");
		check(answer({0x50, 0x5C0}, false) == std::make_pair(0, false), "above 0x5CC, the replies' corner only: the window");
		check(answer({0x50, 0x5C0}, true) == std::make_pair(-1, true), "above 0x5CC with the fixes: it sails");
		check(answer({0x50, 0x700}, false) == std::make_pair(-1, true), "out of both: it sails");
		set_fix_game_bugs(true);
	}

	if (failures == 0) {
		std::printf("expedition_window_test: all good\n");
	}
	return failures == 0 ? 0 : 1;
}
