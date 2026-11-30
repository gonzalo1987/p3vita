#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "p3data/guild_window.hpp"
#include "p3data/player_actions.hpp"
#include "p3data/savegame.hpp"

namespace p3::data {

// The expedition's window (*0x6E5544, vtable 0x679458, 0x1440 bytes: made as the game screen starts, 0x426E40, by
// 0x5B8180, its init 0x5B8410 with parchment.ini [Parchment4]; opened for one of the player's convoys by its +0x120,
// 0x5B8870, from the sea map's send to the expedition's corner, 0x455CD3, or a captain's «yes», 0x45B2A7). Its rules;
// the viewer draws it. Its map is the guild's trading centres' map (0x4F7490 → 0x534A40: trading_map), 400 × 150, at
// (12, 57) of the window (426 × 522): the points here are the map's own.

// A destination ([+0x114 + 4k]: x, y on the map, x −1 none; [+0x124 + 2k] the trading centre there, 0xFF a point of
// the coast; [+0x125 + 2k] its goods' bits: 1 and 2 the centre's two wares offered, as the two ticks set them).
struct ExpeditionDestination {
	int16_t x = -1;
	int16_t y = 0;
	uint8_t centre = 0xFF;
	uint8_t goods = 0;
};

struct ExpeditionWindow {
	uint16_t convoy = 0xFFFF;  // [+0x94]
	bool mediterranean = false;  // [+0xC4]: the map of the Mediterranean (trading_map's), its points scaled
	uint32_t centres = 0;  // [+0xC8]: the finds' trading centres
	// [+0xD4 + 4k]: each world object's place on the map (x −1 off it); [+0x12C + k] whether it is shown (found by
	// then and the player's finds' bit k).
	std::array<int16_t, 15> centre_x{};
	std::array<int16_t, 15> centre_y{};
	std::array<bool, 15> known{};
	uint32_t poor = 0;  // [+0xD0]: the convoy's ships with less than half their hull
	uint8_t chosen = 0xFF;  // [+0xCC]: the centre chosen (its wares told), 0xFF none
	int16_t point_x = -1;  // [+0x110], [+0x112]: the point chosen on the map, x −1 none
	int16_t point_y = 0;
	std::array<ExpeditionDestination, 4> destinations{};
	uint16_t orders = 1;  // [+0xEB8]: 0 explore, 1 trade, 2 contracts (the button's text 0x6B0E5C + 4 · orders)
	bool goods_open = false;  // [+0x1338]: the two ticks shown (the chosen centre's wares offered)
	int goods_of = -1;  // [+0x133C]: the destination whose goods they set, −1 the point chosen's
	std::array<bool, 2> goods{true, true};  // [+0x1178], [+0x117C]: the ticks
	bool fresh = true;  // [+0x1438]: just opened (the destination buttons off until the map is touched or cleared)
	int32_t gold = 0;  // The gold field (+0x140's [+0x188]): the gold the expedition takes
	int32_t most = 0;  // Its most ([+0x180]): the convoy's gold and the merchant's
};

constexpr int kExpeditionMapX = 12;  // The map's place in the window: [+0xB8] (LO_Size)
constexpr int kExpeditionMapY = 57;  // [+0xB0] (TitelHoehe 45) + [+0xB8]
constexpr int kExpeditionCentreReach = 4;  // 0x5BAAC0: a centre within 4 each way of the mouse (from 4 left to 3 right)

// @fn 0x5B8870 (+0x120; nothing if it is open already or the player is past the merchants): the window for `convoy`
// of the local player `merchant`: the map's finds (0x4F7490: his and, a guild member, the members'; past the merchants
// 0x534A40 on the members' alone) and its kind, each world object's place on the map (0x673858 by its [+0x4], scaled
// on the Mediterranean in 32 bits: (x − 186) · 100 / 53) and whether it is shown (its tick [+0x8] before the world's
// and the finds' bit k); the convoy's ships with less than half their hull ([+0x18] < [+0x14] / 2); the gold field's most
// (the merchant's and the convoy's [+0x20], at least 0) and its value the convoy's gold; no point, centre nor
// destination, the orders «Trade», both ticks set, the ticks hidden, fresh. (The window's layout: the viewer's.)
ExpeditionWindow open_expedition_window(const SaveGame& save, uint16_t convoy, uint32_t merchant);
// @fn 0x5B94F0 (+0xF4, each frame, its start): the gold field's most again (the convoy's gold and the merchant's, at
// least 0), its value held under it; with the ticks shown for a destination, its goods' bits from them.
void expedition_window_frame(const SaveGame& save, ExpeditionWindow& w, uint32_t merchant);
// @fn 0x5B92D0 (+0x18, the left button on the map: x, y the map's) and @fn 0x5BAAC0: the destination being set
// forgotten and the window no longer fresh; the first shown centre within `reach` of the point (the game's
// kExpeditionCentreReach: [x − 4, x + 4)) chosen with the point on it, else none and the point where touched; a centre
// whose place is below 0x1E (a town, 0x6B1F20) shows the ticks, both set; else they hide.
void expedition_map_touch(const SaveGame& save, ExpeditionWindow& w, int x, int y, int reach = kExpeditionCentreReach);
// @fn 0x5B9991 (the button «1st» .. «4th», k): the destination k the point chosen (none: the destination cleared), its
// centre and the ticks' bits; then no point, no centre, the ticks hidden.
void expedition_set_destination(ExpeditionWindow& w, int k);
// @fn 0x5B9A7C (the button «Goods» k, on with the destination k a town's centre): the ticks shown for it, from its bits,
// its centre chosen (its wares told), no point.
void expedition_goods_of(ExpeditionWindow& w, int k);
// 0x5B95E1..0x5B9641: a tick touched (shown only), and with a destination's ticks its bits set again.
void expedition_toggle_goods(ExpeditionWindow& w, int i);
// 0x5B9665..0x5B969B: the orders button, the next of three.
void expedition_next_orders(ExpeditionWindow& w);
// 0x5B9B36..0x5B9B9D: «+» 500 more gold, at most the field's most; «−» 500 less, at least 0.
void expedition_gold_step(ExpeditionWindow& w, int sign);
// 0x5B96A0..0x5B9731 (the round button by the map, +0x1350): no point, no centre, no destination being set, the ticks
// hidden, not fresh (the destination buttons on: one pressed with no point clears its destination).
void expedition_clear_point(ExpeditionWindow& w);
// 0x5B9BA2..0x5B9C52: what each control allows: «let's go» with the first or the second destination set (the third or
// the fourth alone don't do: the game's test); the destination buttons once not fresh; «Goods» k with the destination
// k a centre whose place is below 0x1E; «−» with some gold.
bool expedition_can_go(const ExpeditionWindow& w);
bool expedition_goods_enabled(const SaveGame& save, const ExpeditionWindow& w, int k);
// The centre's place ([+0x4] of the world object, 0x6DEFB4 + 0x2C · k): below 0x1E a town (its name 0x6B1F20 +
// 4 · place, its two wares offered), else an Indian tribe.
uint8_t expedition_centre_place(const SaveGame& save, uint8_t centre);
// The centre's wares ([+0x0], [+0x1] offered, [+0x2], [+0x3] wanted).
std::array<uint8_t, 4> expedition_centre_wares(const SaveGame& save, uint8_t centre);
// @fn 0x5B976A..0x5B9954 («let's go»): the operation 0x1E {the gold less the convoy's (at least 0), the convoy, the
// orders}, then for each destination set, in order, 0x1F {the convoy, its number among those set, its point on the
// whole map, its goods' bits}: a centre's place (0x673858), else the map's point, on the Mediterranean scaled back (·
// 53 / 100 + 186, + 16) and one within 16 of the map's left edge x 10 (out to the Atlantic). (Then the window closes:
// the caller.)
std::vector<OperationBytes> expedition_go(const SaveGame& save, const ExpeditionWindow& w);

}  // namespace p3::data
