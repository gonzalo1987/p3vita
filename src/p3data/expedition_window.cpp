#include "p3data/expedition_window.hpp"

#include <algorithm>
#include <cstring>

#include "p3data/game_memory.hpp"

namespace p3::data {

namespace {

constexpr uint32_t kWorldObjects = 0x6DEFB0;  // The 15 world objects, 0x2C bytes each.
constexpr int kMediterraneanX = 186;  // 0x673ADC
constexpr int kMediterraneanY = 16;  // 0x673ADE
constexpr int kMediterraneanScale = 53;  // 0x673AE0

// The gold field's value set (0x45C930): held between 0 ([+0x184]) and its most ([+0x180]).
void set_gold(ExpeditionWindow& w, int32_t v) {
	w.gold = v > w.most ? w.most : v < 0 ? 0 : v;
}

// The convoy's gold and the merchant's, at least 0 (0x5B8AE6..0x5B8B16, 0x5B9509..0x5B9549).
int32_t gold_most(const SaveGame& save, const ExpeditionWindow& w, uint32_t merchant) {
	int32_t carried = 0;
	if (w.convoy < save.convoys.size()) {
		carried = save.convoys[w.convoy].s32(0x20);
	}
	int32_t has = 0;
	if (merchant < save.merchants.size()) {
		has = save.merchants[merchant].memory.s32(0);
	}
	const int32_t most = int32_t(uint32_t(has) + uint32_t(carried));
	return most < 0 ? 0 : most;
}

}  // namespace

uint8_t expedition_centre_place(const SaveGame& save, uint8_t centre) {
	return centre < 15 ? save.globals.u8(kWorldObjects + 0x2C * uint32_t(centre) + 4) : 0xFF;
}

std::array<uint8_t, 4> expedition_centre_wares(const SaveGame& save, uint8_t centre) {
	std::array<uint8_t, 4> w{};
	if (centre < 15) {
		for (uint32_t k = 0; k < 4; ++k) {
			w[k] = save.globals.u8(kWorldObjects + 0x2C * uint32_t(centre) + k);
		}
	}
	return w;
}

ExpeditionWindow open_expedition_window(const SaveGame& save, uint16_t convoy, uint32_t merchant) {
	ExpeditionWindow w;
	w.convoy = convoy;
	const TradingMap map = trading_map(save, guild_map_finds(save, merchant));
	w.mediterranean = map.mediterranean;
	w.centres = map.centres;
	// 0x5B8EAE..0x5B8FCB: each world object's place on the map.
	const uint32_t now = save.globals.u32(global::kWorldTick);
	for (uint32_t k = 0; k < 15; ++k) {
		const uint32_t o = kWorldObjects + 0x2C * k;
		int x = -1;
		int y = 0;
		bool inside = world_centre_place(save.globals.u8(o + 4), x, y);
		if (inside && w.mediterranean) {
			x = (x - kMediterraneanX) * 100 / kMediterraneanScale;
			y = (y - kMediterraneanY) * 100 / kMediterraneanScale;
		}
		inside = inside && x >= 0 && x < kTradingMapWidth && y >= 0 && y < kTradingMapHeight;
		w.centre_x[k] = inside ? int16_t(x) : int16_t(-1);
		w.centre_y[k] = inside ? int16_t(y) : int16_t(0);
		w.known[k] = inside && save.globals.u32(o + 8) < now && (w.centres & (1u << k)) != 0;
	}
	// 0x5B8BA7..0x5B8C16: the convoy's ships with less than half their hull.
	if (convoy < save.convoys.size()) {
		const uint32_t ships = std::min<uint32_t>(save.globals.u16(global::kShipCount), uint32_t(save.ships.size()));
		uint32_t guard = 0;
		for (uint32_t s = save.convoys[convoy].u16(0xA); s < ships && guard < ships; s = save.ships[s].memory.u16(0x6), ++guard) {
			const ShipMemory& m = save.ships[s].memory;
			if (m.s32(0x18) < (m.s32(0x14) >> 1)) {
				++w.poor;
			}
		}
	}
	w.most = gold_most(save, w, merchant);
	set_gold(w, convoy < save.convoys.size() ? save.convoys[convoy].s32(0x20) : 0);
	return w;
}

void expedition_window_frame(const SaveGame& save, ExpeditionWindow& w, uint32_t merchant) {
	w.most = gold_most(save, w, merchant);
	if (w.gold > w.most) {
		set_gold(w, w.most);
	}
	if (w.goods_open && w.goods_of >= 0 && w.goods_of < 4) {
		w.destinations[size_t(w.goods_of)].goods = uint8_t((w.goods[0] ? 1 : 0) | (w.goods[1] ? 2 : 0));
	}
}

void expedition_map_touch(const SaveGame& save, ExpeditionWindow& w, int x, int y, int reach) {
	w.goods_of = -1;
	w.fresh = false;
	uint8_t found = 0xFF;
	for (uint32_t k = 0; k < 15; ++k) {
		if (w.known[k] && w.centre_x[k] - reach <= x && x < w.centre_x[k] + reach && w.centre_y[k] - reach <= y &&
			y < w.centre_y[k] + reach) {
			found = uint8_t(k);
			x = w.centre_x[k];
			y = w.centre_y[k];
			break;
		}
	}
	w.chosen = found;
	if (found < 15 && expedition_centre_place(save, found) < 0x1E) {
		w.goods_open = true;
		w.goods = {true, true};
	} else {
		w.goods_open = false;
	}
	w.point_x = int16_t(x);
	w.point_y = int16_t(y);
}

void expedition_set_destination(ExpeditionWindow& w, int k) {
	if (k < 0 || k >= 4) {
		return;
	}
	ExpeditionDestination& d = w.destinations[size_t(k)];
	d.x = w.point_x;
	d.y = w.point_y;
	d.centre = w.chosen;
	d.goods = uint8_t((w.goods[0] ? 1 : 0) | (w.goods[1] ? 2 : 0));
	w.point_x = -1;
	w.goods_of = -1;
	w.chosen = 0xFF;
	w.goods_open = false;
}

void expedition_goods_of(ExpeditionWindow& w, int k) {
	if (k < 0 || k >= 4) {
		return;
	}
	const ExpeditionDestination& d = w.destinations[size_t(k)];
	w.goods_open = true;
	w.goods = {(d.goods & 1) != 0, (d.goods & 2) != 0};
	w.chosen = d.centre;
	w.point_x = -1;
	w.point_y = -1;
	w.goods_of = k;
}

void expedition_toggle_goods(ExpeditionWindow& w, int i) {
	if (!w.goods_open || i < 0 || i > 1) {
		return;
	}
	w.goods[size_t(i)] = !w.goods[size_t(i)];
	if (w.goods_of >= 0 && w.goods_of < 4) {
		w.destinations[size_t(w.goods_of)].goods = uint8_t((w.goods[0] ? 1 : 0) | (w.goods[1] ? 2 : 0));
	}
}

void expedition_next_orders(ExpeditionWindow& w) {
	w.orders = uint16_t((w.orders + 1) % 3);
}

void expedition_gold_step(ExpeditionWindow& w, int sign) {
	if (sign > 0) {
		set_gold(w, std::min(w.gold + 500, w.most));
	} else if (sign < 0) {
		set_gold(w, w.gold > 500 ? w.gold - 500 : 0);
	}
}

void expedition_clear_point(ExpeditionWindow& w) {
	w.point_x = -1;
	w.point_y = -1;
	w.goods_of = -1;
	w.chosen = 0xFF;
	w.goods_open = false;
	w.fresh = false;
}

bool expedition_can_go(const ExpeditionWindow& w) {
	return w.destinations[0].x >= 0 || w.destinations[1].x >= 0;
}

bool expedition_goods_enabled(const SaveGame& save, const ExpeditionWindow& w, int k) {
	if (k < 0 || k >= 4) {
		return false;
	}
	const uint8_t c = w.destinations[size_t(k)].centre;
	return c < 15 && expedition_centre_place(save, c) < 0x1E;
}

std::vector<OperationBytes> expedition_go(const SaveGame& save, const ExpeditionWindow& w) {
	std::vector<OperationBytes> ops;
	auto put16 = [](OperationBytes& op, size_t at, uint16_t v) { std::memcpy(op.data() + at, &v, 2); };
	OperationBytes leave{};
	const uint32_t code = 0x1E;
	std::memcpy(leave.data(), &code, 4);
	int32_t gold = w.gold - (w.convoy < save.convoys.size() ? save.convoys[w.convoy].s32(0x20) : 0);
	if (gold < 0) {
		gold = 0;
	}
	std::memcpy(leave.data() + 4, &gold, 4);
	put16(leave, 8, w.convoy);
	put16(leave, 0xA, w.orders);
	ops.push_back(leave);
	uint16_t number = 0;
	for (const ExpeditionDestination& d : w.destinations) {
		if (d.x < 0) {
			continue;
		}
		int x = d.x;
		int y = d.y;
		int cx = 0;
		int cy = 0;
		if (d.centre < 15) {
			if (world_centre_place(expedition_centre_place(save, d.centre), cx, cy)) {
				x = cx;
				y = cy;
			} else {
				x = 0;  // (Past the table the game reads what follows it: no world object has such a place.)
				y = 0;
			}
		} else {
			const bool atlantic = w.mediterranean && x < 0x10;
			if (w.mediterranean) {
				x = kMediterraneanScale * x / 100 + kMediterraneanX;
				y = kMediterraneanScale * y / 100 + kMediterraneanY;
			}
			if (atlantic) {
				x = 0xA;
			}
		}
		OperationBytes op{};
		const uint32_t point = 0x1F;
		std::memcpy(op.data(), &point, 4);
		put16(op, 4, w.convoy);
		put16(op, 6, number++);
		put16(op, 8, uint16_t(x));
		put16(op, 0xA, uint16_t(y));
		op[0xC] = d.goods;
		ops.push_back(op);
	}
	return ops;
}

}  // namespace p3::data
