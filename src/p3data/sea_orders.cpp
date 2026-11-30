#include "p3data/sea_orders.hpp"

#include <algorithm>
#include <cstring>

#include "p3data/game_fixes.hpp"
#include "p3data/game_memory.hpp"
#include "p3data/sailing.hpp"
#include "p3data/town_tick/internal.hpp"
#include "p3data/trade.hpp"

namespace p3::data {

namespace {

// 0x66D76C: the 3 river areas (x, y, right, bottom: inside, the edges out), the sea map's ice floes' too.
constexpr int16_t kRiverAreas[3][4] = {{442, 1521, 658, 1691}, {2265, 147, 2332, 453}, {1497, 1263, 1578, 1444}};
constexpr uint32_t kFrozen = 0x4000000;  // A town's [+0x2C8]: its harbour frozen.
constexpr uint8_t kCrew[4] = {5, 8, 10, 12};  // 0x673660: the sailors a ship needs, by type.

bool in_river(int k, int x, int y) {
	const int16_t* a = kRiverAreas[k];
	return y < a[3] && x > a[0] && x < a[2] && y > a[1];
}

// The town table's row of the town t (StadtDaten: 0x6DDB90 + 0x34 · 0x6DE4B8[t], in the globals).
uint32_t town_row(const GlobalMemory& g, uint32_t t) {
	return 0x6DDB90 + 0x34 * uint32_t(g.u8(0x6DE4B8 + t));
}

uint32_t ship_count(const SaveGame& save) {
	return std::min<uint32_t>(save.globals.u16(global::kShipCount), uint32_t(save.ships.size()));
}

bool in_convoy(const SaveGame& save, const SavedShip& ship) {
	const uint16_t c = ship.memory.u16(0x8);
	return c < save.convoy_count() && c < save.convoys.size();
}

uint16_t guide_of(const SaveGame& save, const SavedShip& ship) {
	return save.convoys[ship.memory.u16(0x8)].u16(0x10);
}

OperationBytes sail_to(uint32_t ship, uint32_t town, int x, int y) {
	const uint32_t fields[5] = {0x00, ship, town, uint32_t(x), uint32_t(y)};
	OperationBytes op{};
	std::memcpy(op.data(), fields, sizeof(fields));
	return op;
}

}  // namespace

void SeaReplies::add(const SaveGame& save, uint16_t ship, uint16_t code, bool convoy) {
	const uint32_t ships = save.globals.u16(global::kShipCount);
	const bool common = code == 0 || code == 5 || code == 8 || code == 0xC;
	uint16_t key = 0;
	if (convoy) {
		key = guide_of(save, save.ships[ship]);
	} else {
		key = uint16_t(common ? ships : ships + 1 + ship);
	}
	for (SeaReply& g : groups) {
		if (g.key != key) {
			continue;
		}
		if (!convoy && !common) {
			return;  // (0x455930: a ship's own group there already.)
		}
		if (!convoy) {
			const auto at = std::find(g.ships.begin(), g.ships.end(), ship);
			if (at != g.ships.end()) {
				g.codes[size_t(at - g.ships.begin())] = code;
				return;
			}
		}
		g.ships.push_back(ship);
		g.codes.push_back(code);
		return;
	}
	SeaReply g;
	g.key = key;
	g.ships = {ship};
	g.codes = {code};
	groups.push_back(g);
}

void SeaReplies::too_large(const SaveGame& save, uint16_t ship) {
	(void)save;
	for (SeaReply& g : groups) {
		if (g.key == ship) {
			g.ships.push_back(ship);
			g.codes.push_back(8);
			return;
		}
	}
	SeaReply g;
	g.key = ship;
	g.ships = {ship};
	g.codes = {8};
	g.kind = 8;
	groups.push_back(g);
}

bool SeaReplies::recheck(SaveGame& save, const std::vector<uint16_t>& ships, uint32_t town) {
	const GlobalMemory& g = save.globals;
	const uint32_t count = ship_count(save);
	const uint32_t towns = g.u32(global::kWorldTownCount);
	SeaReply r;
	r.kind = 1;
	r.key = g.u16(global::kShipCount);
	bool ok = true;
	for (const uint16_t s : ships) {
		if (s >= count || save.ships[s].owner() != uint32_t(save.player)) {
			continue;
		}
		SavedShip& ship = save.ships[s];
		const uint32_t t = ship.memory.u8(0x39);
		if (t == town) {
			ok = true;  // (0x454D25)
			continue;
		}
		const bool at_town = t < towns;
		int code = -1;
		if (ship.memory.u16(0x40) < kCrew[ship.memory.u8(0xE) & 3] && at_town) {
			code = 0;
		} else if (recalculate_cargo(ship) < 0 && at_town) {
			code = 1;
		} else if (at_town && ship.memory.s32(0x14) != 0 && ship.memory.s32(0x18) * 100 / ship.memory.s32(0x14) < 20 &&
			ship.memory.u16(0x42) < g.u16(global::kCaptainCount)) {
			code = 2;
		} else if (at_town && int8_t(ship.memory.u8(0x3F)) < 1) {
			code = 3;
		} else if (at_town && ship.status() == 7) {
			code = 5;
		}
		if (code >= 0) {
			r.ships.push_back(s);
			r.codes.push_back(uint16_t(code));
			ok = false;
		}
	}
	if (!ok) {
		groups.insert(groups.begin(), r);
	}
	return ok;
}

bool sea_point_for_type(const SaveGame& save, const Sailing& sailing, int x, int y, int type) {
	const int town = sailing.town_at({int16_t(x), int16_t(y)});
	if (type <= 1) {
		return true;
	}
	const GlobalMemory& g = save.globals;
	const uint32_t towns = g.u32(global::kWorldTownCount);
	for (int k = 0; k < 3; ++k) {
		if (!in_river(k, x, y)) {
			continue;
		}
		if (town < 0 || uint32_t(town) >= towns || g.u8(town_row(g, uint32_t(town)) + 0x2F) != 0) {
			return false;
		}
	}
	return true;
}

bool sea_point_not_frozen(const SaveGame& save, const Sailing& sailing, int x, int y) {
	const GlobalMemory& g = save.globals;
	const uint32_t towns = std::min<uint32_t>(g.u32(global::kWorldTownCount), uint32_t(save.towns.size()));
	const bool fix = fix_game_bugs();
	auto frozen = [&](uint32_t t) {
		const uint32_t bits = fix ? save.towns[t].memory.u32(0x2C8) : uint32_t(g.u16(town_row(g, t) + 0x2C));
		return (bits & kFrozen) != 0;
	};
	const int town = sailing.town_at({int16_t(x), int16_t(y)});
	if (town >= 0 && uint32_t(town) < towns) {
		return !frozen(uint32_t(town));
	}
	for (int k = 0; k < 3; ++k) {
		if (!in_river(k, x, y)) {
			continue;
		}
		for (uint32_t t = 0; t < towns; ++t) {
			if (frozen(t) && in_river(k, g.s32(town_row(g, t)), g.s32(town_row(g, t) + 4))) {
				return false;
			}
		}
	}
	return true;
}

void sea_convoy_date(const SaveGame& save, uint16_t convoy, uint8_t& day, uint8_t& month, uint16_t& year) {
	const uint32_t tick = convoy < save.convoys.size() ? uint32_t(save.convoys[convoy].u16(0x16)) : 0;
	tick::events_mayor_detail::fn_5311d0(tick + save.globals.u32(0x6DE4B4), day, month, year);
}

int sea_convoy_type(const SaveGame& save, const SavedShip& ship) {
	int type = ship.memory.u8(0xE);
	if (in_convoy(save, ship)) {
		const uint32_t ships = ship_count(save);
		int guard = 0;
		for (uint32_t s = save.convoys[ship.memory.u16(0x8)].u16(0xA); s < ships && guard < 0x400;
			 s = save.ships[s].memory.u16(0x6), ++guard) {
			type = std::max(type, int(save.ships[s].memory.u8(0xE)));
		}
	}
	return type;
}

bool check_sea_order(SaveGame& save, SeaReplies& replies, const std::vector<uint16_t>& chosen, uint8_t town, bool flag) {
	replies.flag = flag;
	const size_t before = replies.groups.size();
	const GlobalMemory& g = save.globals;
	const uint32_t ships = ship_count(save);
	const uint32_t towns = g.u32(global::kWorldTownCount);
	const uint32_t player = uint32_t(save.player);
	auto town_memory = [&](uint32_t t) -> const TownMemory& { return save.towns[t].memory; };
	auto town_ok = [&](uint32_t t) { return t < towns && t < save.towns.size(); };
	auto river = [&](const SavedShip& s) {
		const uint8_t type = s.memory.u8(0xE);
		return (type == 2 || type == 3) && town_ok(town) && (town_memory(town).u32(0x2C8) & 1) != 0;
	};
	bool ok = std::any_of(chosen.begin(), chosen.end(),
		[&](uint16_t c) { return c < save.ships.size() && save.ships[c].owner() == player; });
	if (ok) {
		for (const uint16_t c : chosen) {
			if (c >= ships) {
				continue;
			}
			SavedShip& ship = save.ships[c];
			bool guide = false;
			if (in_convoy(save, ship)) {
				const auto& cv = save.convoys[ship.memory.u16(0x8)];
				if (cv.u16(0x10) != c || (cv.u8(0x14) & 0x10)) {
					continue;
				}
				guide = true;
			}
			if (ship.status() == kShipSunk) {
				continue;
			}
			if (guide) {
				const auto& cv = save.convoys[ship.memory.u16(0x8)];
				const uint16_t head = cv.u16(0xA);
				const uint16_t ct = cv.u16(0x1C);
				if (town_ok(ct) && (town_memory(ct).u8(0x2C9) & 2)) {
					replies.add(save, head, 0xA, true);
					ok = false;
					continue;
				}
				if (!ok) {
					continue;  // (0x4550D0: after a problem, no convoy is looked into.)
				}
				if (!(cv.u8(0x14) & 2)) {
					replies.add(save, head, 6, true);
					ok = false;
					continue;
				}
				int guard = 0;
				for (uint32_t m = head; m < ships && guard < 0x400; m = save.ships[m].memory.u16(0x6), ++guard) {
					SavedShip& s = save.ships[m];
					if (s.owner() != player) {
						continue;
					}
					const uint32_t t = s.memory.u8(0x39);
					const bool at_town = t < towns;
					int code = -1;
					uint16_t who = uint16_t(m);
					if (at_town && (town_memory(t).u8(0x2CB) & 4)) {
						code = 0xC;
						who = c;
					} else if (river(s)) {
						code = 8;
					} else {
						const uint16_t lead = guide_of(save, s);
						const bool bad = !tick::ship_ai_detail::fn_519c40(save, int(m)) ||
							s.memory.s32(0x18) < (s.memory.s32(0x14) >> 1);
						if (bad && m == lead && at_town) {
							code = 0;
						} else if (m != lead && s.memory.u16(0x40) < kCrew[s.memory.u8(0xE) & 3] && at_town) {
							code = 0;
						} else if (recalculate_cargo(s) < 0 && at_town) {
							code = 1;
						} else if (at_town && int8_t(s.memory.u8(0x3F)) < 1) {
							code = 3;
						} else if (s.status() == 6) {
							code = 4;
						} else if (s.status() == 7) {
							code = 5;
						}
					}
					if (code >= 0) {
						replies.add(save, who, uint16_t(code), true);
						ok = false;
					}
				}
				continue;
			}
			if (ship.owner() != player) {
				continue;
			}
			const uint32_t t = ship.memory.u8(0x39);
			const bool at_town = t < towns;
			const uint16_t state = ship.status();
			int code = -1;
			if (at_town && (town_memory(t).u8(0x2CB) & 4)) {
				code = 0xC;
			} else if (river(ship)) {
				code = 8;
			} else if (ship.memory.u16(0x40) < kCrew[ship.memory.u8(0xE) & 3] && at_town) {
				code = 0;
			} else if (recalculate_cargo(ship) < 0 && at_town) {
				code = 1;
			} else if (at_town && ship.memory.s32(0x14) != 0 && ship.memory.s32(0x18) * 100 / ship.memory.s32(0x14) < 20 &&
				ship.memory.u16(0x42) < g.u16(global::kCaptainCount)) {
				code = 2;
			} else if (at_town && int8_t(ship.memory.u8(0x3F)) < 1 && !(state == 8 && town == t)) {
				code = 3;
			} else if (state == 6) {
				code = 4;
			} else if (state == 7) {
				code = 5;
			} else if (state == 8) {
				code = 7;
			} else if (state == 9) {
				code = 9;
			} else if (at_town && (town_memory(t).u32(0x2C8) & 0x200)) {
				code = 0xA;
			}
			if (code >= 0) {
				replies.add(save, c, uint16_t(code), false);
				ok = false;
			}
		}
	}
	// 0x455535..0x4556CA: each group added, its case.
	for (size_t i = before; i < replies.groups.size(); ++i) {
		SeaReply& r = replies.groups[i];
		const uint16_t first = r.codes.empty() ? 0 : r.codes[0];
		if (r.key < g.u16(global::kShipCount)) {
			size_t j = 0;
			while (j < r.ships.size() &&
				!(r.ships[j] < save.ships.size() && in_convoy(save, save.ships[r.ships[j]]) &&
					guide_of(save, save.ships[r.ships[j]]) == r.ships[j])) {
				++j;
			}
			if (first == 0xA || first == 0xC) {
				r.kind = first;
			} else if (j < r.ships.size()) {
				r.kind = r.codes[j] == 6 ? 6 : 3;
			} else {
				r.kind = first == 6 ? 6 : 2;
			}
		} else {
			r.kind = first == 4 || first == 7 || first == 9 || first == 0xA || first == 0xC ? first : 1;
		}
	}
	if (ok) {
		replies.flag = false;
	}
	return ok;
}

bool sea_expedition_corner(MapPoint p) {
	return p.y < 0x6C8 && p.y > 0x5CB && p.x < 0x76 && p.x > 0x44;
}

bool sea_expedition_reply_corner(MapPoint p) {
	return p.x < 0x76 && p.x > 0x44 && p.y > 0x5B8 && p.y < 0x695;
}

SeaCornerSend sea_send_corner(SaveGame& save, SeaReplies& replies, const std::vector<uint16_t>& chosen, uint8_t town,
	MapPoint point) {
	SeaCornerSend out;
	const uint32_t ships = ship_count(save);
	auto refuse = [&](const std::vector<uint16_t>& those) {
		out.refused = true;
		for (const uint16_t s : those) {
			out.ops.push_back(route_point_operation(s, 100000, 0, 0));
		}
	};
	if (chosen.size() > 1) {
		refuse(chosen);  // (0x455D58..0x455E70.)
		return out;
	}
	if (chosen.empty() || chosen[0] >= ships) {
		return out;
	}
	const uint16_t ship = chosen[0];
	const uint16_t convoy = save.ships[ship].memory.u16(0x8);
	// 0x455E99: past the convoys' count (its count itself passes: «jbe»); 0x455FCC: not its guide.
	if (convoy > save.convoy_count() || convoy >= save.convoys.size() || save.convoys[convoy].u16(0x10) != ship) {
		refuse(chosen);
		return out;
	}
	check_sea_order(save, replies, chosen, town, false);  // (0x4560F9.)
	for (SeaReply& r : replies.groups) {
		r.point = point;
	}
	if (int(save.ships[ship].owner()) != save.player) {
		return out;
	}
	// 0x456187..0x45623B: a group keyed by the guide holding one of the convoy's ships.
	const GameMemory<0x3C>& c = save.convoys[convoy];
	for (const SeaReply& r : replies.groups) {
		if (r.key != c.u16(0x10)) {
			continue;
		}
		for (const uint16_t s : r.ships) {
			uint32_t guard = 0;
			for (uint32_t m = c.u16(0xA); m < ships && guard < ships; m = save.ships[m].memory.u16(0x6), ++guard) {
				if (m == s) {
					return out;
				}
			}
		}
	}
	if (c.u8(0x14) & 2) {
		out.expedition = convoy;  // (0x456289..0x45629D.)
	}
	return out;
}

std::vector<OperationBytes> sea_send(SaveGame& save, const Sailing& sailing, SeaReplies& replies,
	const std::vector<uint16_t>& chosen, uint8_t town, MapPoint point) {
	std::vector<OperationBytes> ops;
	const uint32_t ships = ship_count(save);
	const uint32_t player = uint32_t(save.player);
	auto mine = [&](uint16_t s) { return s < ships && save.ships[s].owner() == player; };
	// 0x4566C1..0x456748: the chosen convoys' guides.
	std::vector<uint16_t> guides;
	for (const uint16_t s : chosen) {
		if (mine(s) && in_convoy(save, save.ships[s]) && guide_of(save, save.ships[s]) == s) {
			guides.push_back(s);
		}
	}
	auto guide_chosen = [&](const SavedShip& ship) {
		return std::find(guides.begin(), guides.end(), guide_of(save, ship)) != guides.end();
	};
	// 0x456758..0x456B70: a chosen member of a convoy whose guide isn't chosen: the code 4 in its guide's group of the
	// case 0 (the case 0xB, a new group each time, for a convoy in the state 0x16).
	for (const uint16_t s : chosen) {
		if (!mine(s)) {
			continue;
		}
		const SavedShip& ship = save.ships[s];
		if (!in_convoy(save, ship) || guide_chosen(ship) || guide_of(save, ship) == s) {
			continue;
		}
		const uint16_t guide = guide_of(save, ship);
		auto it = std::find_if(replies.groups.begin(), replies.groups.end(),
			[&](const SeaReply& r) { return r.kind == 0 && r.key == guide; });
		if (it != replies.groups.end()) {
			it->ships.push_back(s);
			it->codes.push_back(4);
			continue;
		}
		SeaReply r;
		r.key = guide;
		r.ships = {s};
		r.codes = {4};
		r.kind = save.convoys[ship.memory.u16(0x8)].u16(0x12) == 0x16 ? 0xB : 0;
		replies.groups.push_back(r);
	}
	check_sea_order(save, replies, chosen, town, false);
	for (SeaReply& r : replies.groups) {
		r.point = point;
	}
	// 0x456BDF..0x456F2E: the operations.
	for (const uint16_t s : chosen) {
		if (!mine(s)) {
			continue;
		}
		const SavedShip& ship = save.ships[s];
		const uint16_t state = ship.status();
		if (state == 0x13 || state == kShipSunk || state == 6) {
			continue;
		}
		bool replied = false;
		if (in_convoy(save, ship)) {
			const auto& cv = save.convoys[ship.memory.u16(0x8)];
			for (const SeaReply& r : replies.groups) {
				if (r.key != cv.u16(0x10)) {
					continue;
				}
				for (const uint16_t x : r.ships) {
					int guard = 0;
					for (uint32_t m = cv.u16(0xA); m < ships && guard < 0x400; m = save.ships[m].memory.u16(0x6), ++guard) {
						replied |= m == x;
					}
				}
			}
		} else {
			// (0x456D4F: the groups keyed past the convoys' count, as the game compares.)
			for (const SeaReply& r : replies.groups) {
				if (r.key > save.convoy_count() && std::find(r.ships.begin(), r.ships.end(), s) != r.ships.end()) {
					replied = true;
				}
			}
		}
		if (replied) {
			continue;
		}
		if (in_convoy(save, ship) && guide_chosen(ship) && guide_of(save, ship) != s) {
			continue;
		}
		if (!sea_point_for_type(save, sailing, point.x, point.y, sea_convoy_type(save, ship))) {
			replies.too_large(save, s);
			continue;
		}
		if (!sea_point_not_frozen(save, sailing, point.x, point.y)) {
			continue;
		}
		if (in_convoy(save, ship) && !(save.convoys[ship.memory.u16(0x8)].u8(0x14) & 2)) {
			continue;
		}
		ops.push_back(sail_to(s, town < 0x28 ? town : 0xFF, point.x, point.y));
	}
	return ops;
}

std::vector<OperationBytes> sea_route_point(const SaveGame& save, const Sailing& sailing,
	const std::vector<uint16_t>& chosen, uint32_t step, MapPoint point) {
	std::vector<OperationBytes> ops;
	const uint32_t count = ship_count(save);
	for (const uint16_t s : chosen) {
		if (s >= count) {
			continue;
		}
		const SavedShip& ship = save.ships[s];
		const uint16_t state = ship.status();
		if (sea_point_not_frozen(save, sailing, point.x, point.y) && state != 0x13 && state != kShipSunk && state != 6 &&
			ship.owner() == uint32_t(save.player)) {
			ops.push_back(route_point_operation(s, step, point.x, point.y));
		}
	}
	return ops;
}

std::vector<OperationBytes> sea_send_points(SaveGame& save, const Sailing& sailing, SeaReplies& replies,
	const std::vector<uint16_t>& chosen, const std::vector<MapPoint>& points) {
	std::vector<OperationBytes> ops;
	if (points.empty()) {
		return ops;
	}
	const uint32_t ships = ship_count(save);
	const uint32_t player = uint32_t(save.player);
	auto mine = [&](uint16_t s) { return s < ships && save.ships[s].owner() == player; };
	// 0x45A764..0x45A7CB: the chosen convoys' guides.
	std::vector<uint16_t> guides;
	for (const uint16_t s : chosen) {
		if (mine(s) && in_convoy(save, save.ships[s]) && guide_of(save, save.ships[s]) == s) {
			guides.push_back(s);
		}
	}
	auto guide_chosen = [&](const SavedShip& ship) {
		return std::find(guides.begin(), guides.end(), guide_of(save, ship)) != guides.end();
	};
	// 0x45A7E5..0x45AAB6: the code 4 for a chosen member whose guide isn't chosen, in its guide's group of the case 0.
	for (const uint16_t s : chosen) {
		if (!mine(s)) {
			continue;
		}
		const SavedShip& ship = save.ships[s];
		if (!in_convoy(save, ship) || guide_chosen(ship) || guide_of(save, ship) == s) {
			continue;
		}
		const uint16_t guide = guide_of(save, ship);
		auto it = std::find_if(replies.groups.begin(), replies.groups.end(),
			[&](const SeaReply& r) { return r.kind == 0 && r.key == guide; });
		if (it != replies.groups.end()) {
			it->ships.push_back(s);
			it->codes.push_back(4);
			continue;
		}
		SeaReply r;
		r.key = guide;
		r.ships = {s};
		r.codes = {4};
		replies.groups.push_back(r);
	}
	check_sea_order(save, replies, chosen, 0xFF, false);
	for (SeaReply& r : replies.groups) {
		r.point = {-1, -1};
	}
	// 0x45AB15..0x45AEC8: the operations.
	for (const uint16_t c : chosen) {
		if (c >= ships) {
			continue;
		}
		uint16_t s = c;
		bool replied = false;
		if (in_convoy(save, save.ships[c])) {
			const auto& cv = save.convoys[save.ships[c].memory.u16(0x8)];
			for (const SeaReply& r : replies.groups) {
				if (r.key != cv.u16(0x10)) {
					continue;
				}
				for (const uint16_t x : r.ships) {
					int guard = 0;
					for (uint32_t m = cv.u16(0xA); m < ships && guard < 0x400; m = save.ships[m].memory.u16(0x6), ++guard) {
						replied |= m == x;
					}
				}
			}
			if (replied) {
				continue;
			}
			// (0x45AC12: the convoy's guide among the chosen ships is the one sent.)
			if (std::find(chosen.begin(), chosen.end(), cv.u16(0x10)) != chosen.end()) {
				s = cv.u16(0x10);
			}
		} else {
			for (const SeaReply& r : replies.groups) {
				if (r.key > save.convoy_count() && std::find(r.ships.begin(), r.ships.end(), c) != r.ships.end()) {
					replied = true;
				}
			}
			if (replied) {
				continue;
			}
		}
		if (s >= ships) {
			continue;
		}
		const SavedShip& ship = save.ships[s];
		const int type = sea_convoy_type(save, ship);
		size_t k = 0;
		while (k < points.size() && sea_point_for_type(save, sailing, points[k].x, points[k].y, type)) {
			++k;
		}
		if (k < points.size()) {
			replies.too_large(save, s);
			continue;
		}
		if (!sea_point_not_frozen(save, sailing, points.back().x, points.back().y)) {
			break;  // (0x45ADA8: the rest of the ships left too.)
		}
		if (in_convoy(save, ship)) {
			const uint16_t guide = guide_of(save, ship);
			if (std::any_of(guides.begin(), guides.end(), [&](uint16_t g) { return g != c && guide == g; })) {
				continue;
			}
			if (!(save.convoys[ship.memory.u16(0x8)].u8(0x14) & 2)) {
				continue;
			}
		}
		ops.push_back(route_point_operation(s, kSailRoute, 0, 0));
	}
	return ops;
}

std::vector<OperationBytes> sea_answer(SaveGame& save, const Sailing& sailing, SeaReplies& replies, bool yes) {
	std::vector<OperationBytes> ops;
	if (replies.groups.empty()) {
		return ops;
	}
	const uint32_t count = ship_count(save);
	SeaReply group = replies.groups.front();
	auto pop = [&] { replies.groups.erase(replies.groups.begin()); };
	auto point_ok = [&] { return group.point.x != -1 && group.point.y != -1; };
	auto town_there = [&]() -> uint32_t {
		const int t = sailing.town_at(group.point);
		return t >= 0 ? uint32_t(t) : 0x28;
	};
	auto send = [&](uint16_t s, uint32_t town) {
		if (point_ok()) {
			ops.push_back(sail_to(s, town < 0x28 ? town : 0xFF, group.point.x, group.point.y));
		} else {
			ops.push_back(route_point_operation(s, kSailRoute, 0, 0));
		}
	};
	if (replies.flag) {
		// 0x45AF2F..0x45AFB4.
		if (yes && !group.ships.empty() && group.ships[0] < count) {
			const SavedShip& ship = save.ships[group.ships[0]];
			const uint32_t who = in_convoy(save, ship) ? guide_of(save, ship) : group.ships[0];
			const uint32_t fields[5] = {0x68, who, 1, 0, 0};
			OperationBytes op{};
			std::memcpy(op.data(), fields, sizeof(fields));
			ops.push_back(op);
		}
		pop();
		return ops;
	}
	uint32_t recheck_town = 0xFF;
	bool recheck = false;
	switch (group.kind) {
	case 0:
		if (yes) {
			const uint32_t town = town_there();
			for (const uint16_t s : group.ships) {
				send(s, town);
			}
		}
		recheck = yes;
		break;
	case 3: {
		size_t j = 0;
		while (j < group.ships.size() && !(group.ships[j] < count && in_convoy(save, save.ships[group.ships[j]]) &&
											 guide_of(save, save.ships[group.ships[j]]) == group.ships[j])) {
			++j;
		}
		if (j >= group.codes.size() || group.codes[j] != 4) {
			break;
		}
		[[fallthrough]];
	}
	case 2:
		if (yes) {
			const uint32_t town = town_there();
			// (With the fixes the corner the send took: «La flecha de la expedición a medias».)
			const bool corner =
				fix_game_bugs() ? sea_expedition_corner(group.point) : sea_expedition_reply_corner(group.point);
			if (!corner) {
				send(group.key, town);
			} else if (group.key < count) {
				replies.expedition = int(save.ships[group.key].memory.u16(0x8));  // (0x45B2CF..0x45B2FA.)
			}
		}
		break;
	case 4:
		if (yes) {
			const uint32_t town = town_there();
			for (const uint16_t s : group.ships) {
				if (!point_ok()) {
					ops.push_back(route_point_operation(s, kSailRoute, 0, 0));
				} else if (s < count &&
					!sea_point_for_type(save, sailing, group.point.x, group.point.y, sea_convoy_type(save, save.ships[s]))) {
					replies.too_large(save, s);
				} else {
					send(s, town);
				}
			}
		}
		recheck = yes;
		break;
	case 5:
		return ops;  // (0x45B978: nothing, the group stays.)
	case 7:
		if (yes) {
			recheck_town = town_there();
			for (const uint16_t s : group.ships) {
				send(s, recheck_town);
			}
		}
		recheck = yes;
		break;
	default:
		break;
	}
	pop();
	if (recheck) {
		replies.recheck(save, group.ships, recheck_town);
	}
	return ops;
}

}  // namespace p3::data
