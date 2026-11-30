// The living town, part 9: a siege in the town view (re/emu/sesion50/README.md «Part 9»). The game's view keeps its
// part of the siege in the besieging army itself (SiegeArmyMemory: the fields only its view writes) and in the siege
// object's [+0xC..+0x100F]; here they are TownLife's (scene_, siege_view_), by the same offsets, and the army's own
// fields are read from the engine's (siege_w_.army: the world the frame or the army's tick point gives). The engine
// never sees what the view does: the game's view writes some fields the simulation reads too (the troops [+0x21E] of
// a soldier gone off the map in a retreat, 0x55F5C4; [+0x3C] while arriving, 0x62C927; the ammunition zeroed with the
// ram wrecked, 0x577E77; the trebuchets [+0x22E] of one gone off the map, 0x565A12), which the viewer gives back to the engine (TownLife::take_siege_writes, apply_siege_writes:
// the user's choice, 2026-11-28; the view's rand() stays its own: roadmap, section 8).
//
// The army's view methods (`this` the army): 0x631A50 each frame, 0x62C730 the scene built, 0x62F5A0 taken away;
// the flow field its soldiers walk down to its target (0x62B860 its target, 0x62BE90 its seeds, 0x632A20 / 0x632E90
// its queue, 0x633060 a step of its spread, 0x62B9C0 a cell's distance, 0x62BD50 / 0x62C0A0 a cell barred and its
// neighbours relaxed, 0x62B410 where the army may walk); the layout (0x62C630 its road in, 0x62C340 its tents'
// cells, 0x631730 the other roads' points, 0x630640 the retreat's point); the tents (0x62DD70) and the ranks
// (0x62D170).

#include <algorithm>
#include <cmath>
#include <cstring>

#include "p3data/battle/battle_math.hpp"
#include "p3data/game_fixes.hpp"
#include "p3data/game_memory.hpp"
#include "p3data/town_life.hpp"
#include "p3data/town_tick/internal.hpp"

namespace p3::data {

namespace {

// The view's directions (*0x677929..0x67792F: 0x20 NE, 0x40 E, 0x60 SE, 0x80 S, 0xA0 SW, 0xC0 W, 0xE0 NW).
constexpr uint8_t kNE = 0x20;
constexpr uint8_t kSE = 0x60;
constexpr uint8_t kS = 0x80;
constexpr uint8_t kSW = 0xA0;
constexpr uint8_t kNW = 0xE0;
// 0x67B610, 0x67B620: a ring's steps around a cell (from its NW: the four diagonal neighbours; from its N: the four
// straight ones), x and y.
constexpr int kRingX[8] = {1, 0, -1, 0, 1, -1, -1, 1};
constexpr int kRingY[8] = {0, 2, 0, -2, 2, 2, -2, -2};

// The cell's ground and object classes (the view's [+0xC308], [+0xC30C] through their tile's +0x50).
constexpr int kGateClass = 0x2F;
constexpr uint8_t kPathClass = 0x18;

bool effect_moved(Creature& e, int px, int py, uint8_t dir);  // 0x57A4A0 (below)

// __ftol(sqrt(d)) of the view's distances (truncated).
int root(int32_t d) { return int(std::sqrt(double(d))); }
int cell_distance(int x0, int y0, int x1, int y1) {
	const int dx = (x0 - x1) * 2;
	const int dy = y0 - y1;
	return root(dy * dy + dx * dx);
}

// The view's isometric distances (0x561520..): a difference of rows' pixels · 17 / 11 (34 · dy · 0x2E8BA2E9 >> 34,
// rounded towards 0) and back (22 · v · 0x78787879 >> 36).
int32_t rows_to_cols(int32_t dy) {
	const int32_t hi = int32_t((int64_t(34 * dy) * 0x2E8BA2E9LL) >> 32);
	const int32_t q = hi >> 2;
	return q + (q < 0 ? 1 : 0);
}
// The same from 17 · dy (0x578849, 0x579457's: (17 · dy · 0x2E8BA2E9 >> 32) >> 1, rounded towards 0).
int32_t rows_to_cols17(int32_t dy) {
	const int32_t hi = int32_t((int64_t(17 * dy) * 0x2E8BA2E9LL) >> 32);
	const int32_t q = hi >> 1;
	return q + (q < 0 ? 1 : 0);
}
// 0x672F84 (s8): each building type's class; 0x672F64 and 0x672F74: each class's footprint, its rows and columns
// (also player_actions.cpp's kBuildClass, kClassDepth, kClassWidth).
constexpr int8_t kBuildClass[0x39] = {3, 7, 0, 0, 4, 0, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 10, 10, 3, 2, 3, 0, 0, 3, 0, 5, 3, 2, 2, 3, 6, 7, 6, 6, 6, 6, 6, 6, 8, 9, 8, 9};
constexpr int8_t kClassRows[16] = {2, 3, 3, 4, 4, 1, 2, 4, 2, 6, 6, 5, 3, 1, 1, 1};
constexpr int8_t kClassCols[16] = {3, 2, 4, 3, 5, 1, 2, 6, 6, 2, 4, 5, 3, 1, 1, 1};

int32_t cols_to_rows(int32_t v) {
	const int32_t hi = int32_t((int64_t(22 * v) * 0x78787879LL) >> 32);
	const int32_t q = hi >> 4;
	return q + (q < 0 ? 1 : 0);
}

void cell_step(int& x, int& y, uint8_t dir) {
	// 0x58B740 (no bounds: the callers test them).
	switch (dir) {
	case 0x00: y -= 2; break;
	case 0x40: x += 1; break;
	case 0x80: y += 2; break;
	case 0xC0: x -= 1; break;
	case 0x20: x += y & 1; y -= 1; break;
	case 0x60: x += y & 1; y += 1; break;
	case 0xA0: y += 1; x -= y & 1; break;
	case 0xE0: y -= 1; x -= y & 1; break;
	default: break;
	}
}

// The army's grid ([+0x70]: a byte a cell, the kinds standing there or going to: 1 a bowman or another, 2 a swordsman,
// 4 a ladder soldier, 8 a trebuchet, 0x10 the ram), only while the army attacks: 0x630CC0 a kind added, 0x630D40 taken
// away, 0x630C40 the cell taken (its byte at least `f6`).
bool grid_cell(const std::vector<uint8_t>& g, const LifeMap& m, int x, int y) {
	return !g.empty() && m.in(x, y);
}

}  // namespace

void apply_siege_writes(SaveGame& save, size_t town, const TownLife::SiegeWrites& w) {
	if (town >= save.siege_extras.size() || !save.siege_extras[town].army) {
		return;
	}
	SiegeArmyMemory& a = *save.siege_extras[town].army;
	for (size_t k = 0; k < w.troops_off.size(); ++k) {
		for (uint16_t n = w.troops_off[k]; n > 0 && a.u16(0x21E + 4 * uint32_t(k)) != 0; --n) {
			--a.u16(0x21E + 4 * uint32_t(k));
		}
	}
	for (uint16_t n = w.trebuchets_off; n > 0 && a.u16(0x22E) != 0; --n) {
		--a.u16(0x22E);
	}
	if (w.ammo_zeroed) {
		a.u32(0x4) = 0;
	}
	if (w.ransom_zeroed) {
		a.u16(0x3C) = 0;
	}
}

SiegeWorld siege_world(const SaveGame& save, size_t town, const SiegeArmyMemory* army) {
	SiegeWorld w;
	if (town >= save.towns.size()) {
		return w;
	}
	// The town's own (its soldiers on duty in peace too, 0x595CA0, 0x596EE0, 0x59A6A0).
	w.town = int(town);
	w.tick = save.tick();
	w.ransom_tick = town < save.sieges.size() ? save.sieges[town].u32(0x0) : 0;
	w.records = &save.towns[town].records;
	for (size_t k = 0; k < 4; ++k) {
		w.guards[k] = save.towns[town].memory.u8(0x998 + k);
	}
	w.walls_head = save.towns[town].memory.u16(0x768);
	w.record_count = save.towns[town].memory.u16(0x776);
	w.walls_level = tick::facilities_detail::fn_5252f0(save, int(town));
	w.pitch = save.towns[town].memory.u32(0x40);
	if (town >= save.siege_extras.size() || !save.siege_extras[town].army) {
		return w;
	}
	w.present = true;
	w.army = army ? *army : *save.siege_extras[town].army;
	const SiegeExtras& ex = save.siege_extras[town];
	for (const GameMemory<0xC>& e : ex.army_targets) {
		SiegeWorld::Target t;
		if (const BuildingRecord* r = w.record(e.u32(0x8))) {
			t.x = r->x;
			t.y = r->y;
			t.pending = r->pending;
			t.type = r->type;
		}
		w.targets.push_back(t);
	}
	const size_t k = w.army.u8(0x6C);
	if (w.army.u32(0x250) != 0 && k < ex.army_targets.size()) {
		if (const BuildingRecord* r = w.record(ex.army_targets[k].u32(0x8))) {
			w.target_x = r->x;
			w.target_y = r->y;
		}
	}
	return w;
}

Creature* TownLife::creature(uint16_t id) {
	if (id == 0) {
		return nullptr;
	}
	for (Creature& c : creatures_) {
		if (c.id == id) {
			return &c;
		}
	}
	for (Creature& c : made_) {
		if (c.id == id) {
			return &c;
		}
	}
	return nullptr;
}

// [+0x3A] above [+0x6A] when retreating, else troops left ([+0x21E]): the army still attacks (0x629C30, 0x631AB8,
// 0x62C762).
bool TownLife::siege_attacking() const {
	const SiegeArmyMemory& a = army();
	return a.u16(0x3A) != 0 ? a.u16(0x3A) > a.u16(0x6A) : a.u16(0x21E) > 0;
}

bool TownLife::siege_on() const { return siege_w_.present && siege_attacking(); }

uint16_t TownLife::flow_at(int x, int y) const {
	const size_t i = size_t(y) * size_t(map_.width) + size_t(x);
	return map_.in(x, y) && i < flow_.size() ? flow_[i] : 0xFFFF;
}

// @fn 0x62B410: whether the army may walk a cell (`groups`: the arriving groups' way, [+0x6F] ≠ 0xFF). The gate's flanks
// ([+0x5CA], [+0x5CE] and [+0x5CC], [+0x5D0]) always; a cell with an object only if it is a node or a spawner, or a
// gate's piece on a street: one of the three gates' cells (within 2 columns and 4 rows of its record) only the
// attacked one's ([+0x6D]) once the army is beaten ([+0x78]), the walls' others not; the ground a street, its edge or
// grass, or a path: inside the town always, outside it (with `groups`) not within the ram's distance of the gate (at
// most 25) while the army attacks, and once beaten not within 5 of it.
bool TownLife::siege_walkable(int x, int y, bool groups) {
	const SiegeArmyMemory& a = army();
	if (!map_.in(x, y)) {
		return false;
	}
	if ((x == a.u16(0x5CA) && y == a.u16(0x5CE)) || (x == a.u16(0x5CC) && y == a.u16(0x5D0))) {
		return true;
	}
	const uint8_t ground = map_.ground_at(x, y);
	const int object = map_.object_at(x, y);
	if (object >= 0) {
		if (object == kGateClass) {
			if (ground != 0x18 && ground != 0x10 && ground != 0x17) {
				return false;
			}
			for (int k = 0; k < 3; ++k) {
				const BuildingRecord* r = siege_w_.record(a.u32(0x244 + 4 * size_t(k)));
				if (!r) {
					continue;
				}
				if (std::abs(int(r->x) - x) <= 2 && std::abs(int(r->y) - y) <= 4) {
					return k == a.u8(0x6D) && a.u8(0x78) != 0;
				}
			}
			return true;
		}
		if (object != 0x30 && object != 0x31) {
			return false;
		}
	}
	if (ground == 0x10 || ground == 0x17 || ground == 0x28) {
		return true;
	}
	if (ground != kPathClass) {
		return false;
	}
	if (map_.inside(x, y)) {
		return true;
	}
	const int gx = int(int16_t(a.u16(0x8)));
	const int gy = int(int16_t(a.u16(0xA)));
	const Creature* ram = nullptr;
	for (const Creature& c : creatures_) {
		if (c.id == scene_.u32(0x574) && c.id != 0) {
			ram = &c;
		}
	}
	if (a.u8(0x78) == 0) {
		int reach = 0x19;
		if (ram) {
			const TownCell2 rc = life_pixel_cell(ram->px(), ram->py());
			reach = std::min(cell_distance(gx, gy, rc[0], rc[1]), 0x19);
		}
		return !groups || cell_distance(gx, gy, x, y) > reach;
	}
	int reach = 0xFFFF;
	if (ram) {
		const TownCell2 rc = life_pixel_cell(ram->px(), ram->py());
		reach = cell_distance(gx, gy, rc[0], rc[1]) & 0xFFFF;
	}
	if (!groups) {
		return true;
	}
	const int d = cell_distance(gx, gy, x, y) & 0xFFFF;
	return d >= reach + 5 || d + 5 <= reach;
}

// @fn 0x62B830: the field cleared ([+0x77] off).
void TownLife::flow_reset() {
	std::fill(flow_.begin(), flow_.end(), 0);
	scene_.u8(0x77) = 0;
}

// @fn 0x62B860: the army's target (x, y): the field cleared, its queue freed, seeded from the target, and on ([+0x77]).
void TownLife::flow_target(int x, int y, bool groups) {
	if (!map_.in(x, y)) {
		return;
	}
	flow_.assign(size_t(map_.width) * size_t(map_.height), 0);
	scene_.u8(0x77) = 0;
	flow_nodes_.clear();
	scene_.u16(0x590) = 0;
	scene_.u16(0x592) = 0;
	scene_.u16(0x10) = uint16_t(x);
	scene_.u16(0x12) = uint16_t(y);
	flow_seed(groups);
	scene_.u8(0x77) = 1;
}

// @fn 0x62BE90: the field's seeds at the target ([+0x10], [+0x12]) at the distance 2 ([+0x5A0]); a target the army can't
// walk seeds the walkable cells round it, ring after ring of the four diagonals' ways while a ring finds more (from
// the third, only with `groups`); a side whose cell is walkable only without the groups' rule stops there unseeded.
void TownLife::flow_seed(bool groups) {
	const SiegeArmyMemory& a = army();
	scene_.u16(0x5A0) = 2;
	const bool arriving = a.u8(0x6F) != 0xFF;
	const int tx = scene_.u16(0x10);
	const int ty = scene_.u16(0x12);
	if (siege_walkable(tx, ty, arriving)) {
		flow_[size_t(ty) * size_t(map_.width) + size_t(tx)] = scene_.u16(0x5A0);
		flow_push(tx, ty);
		scene_.u8(0x5D5) = 0;
		return;
	}
	uint32_t best = 0xFFFF;
	bool done[4] = {};
	uint16_t ring = 1;
	for (;;) {
		for (uint32_t d = 0x20; d < 0x100; d += 0x40) {
			const uint32_t side = d >> 6;
			if (done[side]) {
				continue;
			}
			int x = tx;
			int y = ty;
			for (uint16_t k = 0; k < ring; ++k) {
				cell_step(x, y, uint8_t(d));
			}
			if (!map_.in(x, y)) {
				continue;
			}
			if (siege_walkable(x, y, arriving)) {
				best = ring;
				done[side] = true;
				flow_[size_t(y) * size_t(map_.width) + size_t(x)] = scene_.u16(0x5A0);
				flow_push(x, y);
			} else {
				flow_[size_t(y) * size_t(map_.width) + size_t(x)] = 0xFFFF;
				if (siege_walkable(x, y, false)) {
					done[side] = true;
				}
			}
		}
		if (ring > 2 && !groups) {
			break;
		}
		++ring;
		if (best < uint32_t(ring - 1)) {
			break;
		}
	}
	scene_.u8(0x5D5) = 0;
}

// @fn 0x632A20: a cell into the field's queue (a ring of nodes [+0x5D8], 50 more each time it is full: [+0x590] their
// count, [+0x592] the next to take, [+0x594], [+0x596], [+0x598] the ends of the cells at the current distance
// [+0x5A0], one more and two more, [+0x59A] the last taken; farther ones after it), by its distance.
void TownLife::flow_push(int x, int y) {
	const uint16_t d = flow_at(x, y);
	if (d == 0xFFFF) {
		return;
	}
	auto& n = flow_nodes_;
	if (scene_.u16(0x590) == 0) {
		scene_.u16(0x590) = 0x32;
		n.assign(0x32, FlowNode{});
		for (uint16_t i = 0; i + 1 < 0x32; ++i) {
			n[i].next = uint16_t(i + 1);
		}
		n[0x31].next = 0;
		scene_.u16(0x592) = 0;
		for (uint32_t e = 0x594; e <= 0x59A; e += 2) {
			scene_.u16(e) = 0x31;
		}
	} else if (n[scene_.u16(0x59A)].next == scene_.u16(0x592) && scene_.u8(0x5D5) != 0) {
		const uint16_t first = scene_.u16(0x590);
		scene_.u16(0x590) = uint16_t(first + 0x32);
		n.resize(scene_.u16(0x590));
		for (uint16_t i = first; i + 1 < scene_.u16(0x590); ++i) {
			n[i].next = uint16_t(i + 1);
		}
		n[size_t(scene_.u16(0x590) - 1)].next = scene_.u16(0x592);
		n[scene_.u16(0x59A)].next = first;
	}
	const uint16_t free = n[scene_.u16(0x59A)].next;
	const uint16_t cur = scene_.u16(0x5A0);
	auto insert_after = [&](uint32_t end) {
		const uint16_t e = scene_.u16(end);
		n[scene_.u16(0x59A)].next = n[free].next;
		n[free].next = n[e].next;
		n[e].next = free;
		for (uint32_t other = 0x59A; other > end; other -= 2) {
			if (scene_.u16(other) == e) {
				scene_.u16(other) = free;
			}
		}
		scene_.u16(end) = free;
	};
	if (d <= cur) {
		insert_after(0x594);
	} else if (d == cur + 1) {
		insert_after(0x596);
	} else if (d == cur + 2) {
		insert_after(0x598);
	} else {
		scene_.u16(0x59A) = free;
	}
	n[free].x = uint16_t(x);
	n[free].y = uint16_t(y);
	scene_.u8(0x5D5) = 1;
}

// @fn 0x632E90: the next cell out of the queue; past the end of a distance's cells the current distance goes on (by 1
// from the first end, by 2 from the others; the queue freed when empty); a cell whose distance grew since it was put
// in goes back in and the next is taken.
bool TownLife::flow_pop(uint16_t& x, uint16_t& y) {
	auto& n = flow_nodes_;
	for (;;) {
		if (n.empty()) {
			return false;
		}
		const uint16_t head = scene_.u16(0x592);
		x = n[head].x;
		y = n[head].y;
		const uint16_t next = n[head].next;
		scene_.u16(0x592) = next;
		if (n[scene_.u16(0x59A)].next == next) {
			scene_.u16(0x5A0) = uint16_t(scene_.u16(0x5A0) + 2);
			n.clear();
			scene_.u16(0x590) = 0;
			scene_.u16(0x592) = 0;
			scene_.u8(0x5D5) = 0;
			return true;
		}
		if (n[scene_.u16(0x598)].next == next) {
			scene_.u16(0x5A0) = uint16_t(scene_.u16(0x5A0) + 2);
			scene_.u16(0x594) = scene_.u16(0x59A);
			scene_.u16(0x596) = scene_.u16(0x59A);
			scene_.u16(0x598) = scene_.u16(0x59A);
		} else if (n[scene_.u16(0x596)].next == next) {
			scene_.u16(0x5A0) = uint16_t(scene_.u16(0x5A0) + 2);
			scene_.u16(0x594) = scene_.u16(0x598);
			scene_.u16(0x596) = scene_.u16(0x59A);
			scene_.u16(0x598) = scene_.u16(0x59A);
		} else if (n[scene_.u16(0x594)].next == next) {
			scene_.u16(0x5A0) = uint16_t(scene_.u16(0x5A0) + 1);
			scene_.u16(0x594) = scene_.u16(0x596);
			scene_.u16(0x596) = scene_.u16(0x598);
			scene_.u16(0x598) = scene_.u16(0x59A);
		} else if (scene_.u16(0x5A0) < flow_at(x, y)) {
			flow_push(x, y);
			continue;
		}
		scene_.u8(0x5D5) = 0;
		return true;
	}
}

// @fn 0x633060: a step of the field's spread: the next cell out, its eight neighbours (the diagonals first, at its
// distance + 2, then the straight ones, + 3) given a distance when they have none (walkable by the groups' rule; else,
// with groups arriving, walkable without it at + 0x102; else barred) and put in, or lowered when it comes nearer
// (not put in again).
void TownLife::flow_expand() {
	uint16_t px = 0;
	uint16_t py = 0;
	if (!flow_pop(px, py)) {
		return;
	}
	const SiegeArmyMemory& a = army();
	const bool arriving = a.u8(0x6F) != 0xFF;
	const uint32_t d = flow_at(px, py);
	int x = px;
	int y = py;
	cell_step(x, y, kNW);
	for (uint32_t ring = 0; ring < 2; ++ring) {
		for (uint32_t k = ring * 4; k < ring * 4 + 4; ++k) {
			if (map_.in(x, y)) {
				uint16_t& v = flow_[size_t(y) * size_t(map_.width) + size_t(x)];
				if (v == 0) {
					if (siege_walkable(x, y, arriving)) {
						v = uint16_t(d + ring + 2);
						flow_push(x, y);
					} else if (arriving && siege_walkable(x, y, false)) {
						v = uint16_t(d + ring + 0x102);
						flow_push(x, y);
					} else {
						v = 0xFFFF;
					}
				} else if (v != 0xFFFF) {
					const uint32_t c = d + ring;
					bool lowered = false;
					if (v > c + 2 && siege_walkable(x, y, arriving)) {
						lowered = true;
						if (v > d) {
							v = uint16_t(c + 2);
						} else {
							v = uint16_t(c + 2);
							flow_push(x, y);
						}
					}
					if (!lowered && arriving && v > c + 0x102 && siege_walkable(x, y, false)) {
						v = uint16_t(c + 0x102);
					}
				}
			}
			x += kRingX[k];
			y += kRingY[k];
		}
		cell_step(x, y, kNE);
	}
}

// @fn 0x62B9C0: a cell's distance down the field (spread until it has one; its half), 0xFFFF without the field.
uint16_t TownLife::siege_distance(int x, int y) {
	if (scene_.u8(0x77) == 0 || !map_.in(x, y)) {
		return 0xFFFF;
	}
	while (flow_at(x, y) == 0) {
		if (scene_.u16(0x590) == 0) {
			return 0xFFFF;
		}
		flow_expand();
	}
	return uint16_t(flow_at(x, y) >> 1);
}

// @fn 0x62C0A0: a cell's distance worked out again from its neighbours' (the least, + its ring), and, changed, its
// neighbours that came through it done again. Game bug: the first loop goes to its second ring without the step to
// the north (its straight neighbours read from the north-west: other cells), and the cell it then sets is the one
// south of its north-west neighbour (to its south-west); reproduced (the view's paths), fixed behind fix_game_bugs()
// (the step north between the rings: its straight neighbours, and the cell itself set; roadmap «Los despistes del
// asedio»).
void TownLife::flow_relax(int x0, int y0) {
	int x = x0;
	int y = y0;
	cell_step(x, y, kNW);
	uint32_t best = 0xFFFF;
	for (uint32_t ring = 0; ring < 2; ++ring) {
		for (uint32_t k = ring * 4; k < ring * 4 + 4; ++k) {
			const uint16_t v = flow_at(x, y);
			if (map_.in(x, y) && v != 0 && uint32_t(v) + ring < (best & 0xFFFF)) {
				best = uint16_t(v + ring);
			}
			x += kRingX[k];
			y += kRingY[k];
		}
		if (ring == 0 && fix_game_bugs()) {
			cell_step(x, y, kNE);
		}
	}
	cell_step(x, y, kS);
	if (!map_.in(x, y)) {
		return;
	}
	uint16_t& cell = flow_[size_t(y) * size_t(map_.width) + size_t(x)];
	const uint16_t v = cell;
	const uint16_t through = uint16_t(v + 2);
	if (best == 0xFFFF) {
		if (v == 0xFFFF || v == 0) {
			return;
		}
		cell = 0;
	} else {
		if (v == uint16_t(best + 2)) {
			return;
		}
		cell = uint16_t(best + 2);
	}
	if (through < 3) {
		return;
	}
	cell_step(x, y, kNW);
	for (uint32_t ring = 0; ring < 2; ++ring) {
		for (uint32_t k = ring * 4; k < ring * 4 + 4; ++k) {
			if (map_.in(x, y) && flow_at(x, y) == uint16_t(through + ring)) {
				flow_relax(x, y);
			}
			x += kRingX[k];
			y += kRingY[k];
		}
		cell_step(x, y, kNE);
	}
}

// @fn 0x62BD50: a cell barred (a tent there) and its neighbours that came through it worked out again.
void TownLife::flow_bar(int x0, int y0) {
	if (!map_.in(x0, y0) || flow_.empty()) {
		return;
	}
	uint16_t& cell = flow_[size_t(y0) * size_t(map_.width) + size_t(x0)];
	const uint16_t through = uint16_t(cell + 2);
	cell = 0xFFFF;
	if (through < 3) {
		return;
	}
	int x = x0;
	int y = y0;
	cell_step(x, y, kNW);
	for (uint32_t ring = 0; ring < 2; ++ring) {
		for (uint32_t k = ring * 4; k < ring * 4 + 4; ++k) {
			if (map_.in(x, y) && flow_at(x, y) == uint16_t(through + ring)) {
				flow_relax(x, y);
			}
			x += kRingX[k];
			y += kRingY[k];
		}
		cell_step(x, y, kNE);
	}
}


// @fn 0x62C630: the land road in (`.nodes` tag 1) one of whose points lies within 4 cells of the attacked gate's cell
// ([+0x8], [+0xA]; distance² < 0x10, x doubled): the army's road ([+0x76]) and its first point's cell (the map's edge,
// [+0x36], [+0x38]); the first such road and point. Nothing when none is.
void TownLife::siege_road(uint16_t& x, uint16_t& y) {
	const SiegeArmyMemory& a = army();
	if (town_.nodes.size() <= 1) {
		return;
	}
	const std::vector<TownPath>& roads = town_.nodes[1];
	for (size_t r = 0; r < 3 && r < roads.size(); ++r) {
		for (const TownCell2& p : roads[r]) {
			const TownCell2 c = life_pixel_cell(p[0], p[1]);
			const int dx = (int(a.u16(0x8)) - c[0]) * 2;
			const int dy = int(a.u16(0xA)) - c[1];
			if (dy * dy + dx * dx < 0x10) {
				const TownCell2 first = life_pixel_cell(roads[r][0][0], roads[r][0][1]);
				x = uint16_t(first[0]);
				y = uint16_t(first[1]);
				scene_.u8(0x76) = uint8_t(r);
				return;
			}
		}
	}
}

// @fn 0x62C340: the tents' cells (`.spawn` tag 4): the nearest to the road's start ([+0x36], [+0x38]; distance² with x
// doubled), then the others within distance² 0x4C9 of it, at most the army's [+0x5D4] in all ([+0x5AA + 2·i],
// [+0x5B6 + 2·i]; [+0x5D4] then their count, [+0x14], [+0x16] their mean); for each of the two other roads ((road + 1
// + j) % 3) the cell nearest its first point ([+0x5C2 + 2·j], [+0x5C6 + 2·j]).
void TownLife::siege_tent_cells() {
	if (town_.spawn.size() <= 4 || town_.spawn[4].empty()) {
		return;
	}
	const std::vector<TownCell2>& cells = town_.spawn[4];
	const size_t count = std::min<size_t>(cells.size(), 0xFF);
	int32_t best = 0x7FFFFFF;
	for (size_t i = 0; i < count; ++i) {
		const int dx = (int(scene_.u16(0x36)) - cells[i][0]) * 2;
		const int dy = int(scene_.u16(0x38)) - cells[i][1];
		const int32_t d = dy * dy + dx * dx;
		if (d < best) {
			best = d;
			scene_.u16(0x5AA) = uint16_t(cells[i][0]);
			scene_.u16(0x5B6) = uint16_t(cells[i][1]);
		}
	}
	uint8_t n = 1;
	for (size_t i = 0; i < count; ++i) {
		const int dx = (int(scene_.u16(0x5AA)) - cells[i][0]) * 2;
		const int dy = int(scene_.u16(0x5B6)) - cells[i][1];
		const int32_t d = dy * dy + dx * dx;
		if (d < 0x4C9 && n < scene_.u8(0x5D4) && d != 0) {
			scene_.u16(0x5AA + 2 * size_t(n)) = uint16_t(cells[i][0]);
			scene_.u16(0x5B6 + 2 * size_t(n)) = uint16_t(cells[i][1]);
			++n;
		}
	}
	uint32_t sx = 0;
	uint32_t sy = 0;
	for (uint8_t i = 0; i < n; ++i) {
		sx = uint16_t(sx + scene_.u16(0x5AA + 2 * size_t(i)));
		sy = uint16_t(sy + scene_.u16(0x5B6 + 2 * size_t(i)));
	}
	scene_.u8(0x5D4) = n;
	scene_.u16(0x14) = uint16_t(sx / n);
	scene_.u16(0x16) = uint16_t(sy / n);
	if (town_.nodes.size() <= 1) {
		return;
	}
	for (size_t j = 0; j < 2; ++j) {
		const size_t r = (size_t(scene_.u8(0x76)) + j + 1) % 3;
		if (r >= town_.nodes[1].size() || town_.nodes[1][r].empty()) {
			continue;
		}
		const TownCell2 start = life_pixel_cell(town_.nodes[1][r][0][0], town_.nodes[1][r][0][1]);
		best = 0x7FFFFFF;
		for (size_t i = 0; i < count; ++i) {
			const int dx = (start[0] - cells[i][0]) * 2;
			const int dy = start[1] - cells[i][1];
			const int32_t d = dy * dy + dx * dx;
			if (d < best) {
				best = d;
				scene_.u16(0x5C2 + 2 * j) = uint16_t(cells[i][0]);
				scene_.u16(0x5C6 + 2 * j) = uint16_t(cells[i][1]);
			}
		}
	}
}

// @fn 0x631940: two steps from (x, y) in `dir` the ground is a path (class 0x18).
bool TownLife::siege_path_ahead(int x, int y, uint8_t dir) {
	cell_step(x, y, dir);
	cell_step(x, y, dir);
	return map_.in(x, y) && map_.ground_at(x, y) == kPathClass;
}

// @fn 0x631730: for each of the two other roads ((road + 1 + j) % 3), its road in's first point's cell ([+0x46 + 4·j],
// [+0x4E + 4·j]) and its road out's last ([+0x48 + 4·j], [+0x50 + 4·j]); the road in's first way (a diagonal, from its
// first point to its second: [+0x74 + j]); walked that way from its first cell along the path while it comes nearer
// that road's tent cell ([+0x5C2 + 2·j], [+0x5C6 + 2·j]; distance² without doubling): the cell reached ([+0x56 + 4·j],
// [+0x5E + 4·j]; the step that went farther kept) and the one a quarter turn left of it ([+0x58 + 4·j], [+0x60 + 4·j]).
// The four soldiers there watch those roads (0x62D170's last part).
void TownLife::siege_side_roads() {
	if (town_.nodes.size() <= 2) {
		return;
	}
	for (size_t j = 0; j < 2; ++j) {
		const size_t r = (size_t(scene_.u8(0x76)) + j + 1) % 3;
		if (r >= town_.nodes[1].size() || r >= town_.nodes[2].size() || town_.nodes[1][r].size() < 2 ||
			town_.nodes[2][r].empty()) {
			continue;
		}
		const TownPath& out = town_.nodes[2][r];
		const TownCell2 last = life_pixel_cell(out.back()[0], out.back()[1]);
		scene_.u16(0x48 + 4 * j) = uint16_t(last[0]);
		scene_.u16(0x50 + 4 * j) = uint16_t(last[1]);
		const TownPath& in = town_.nodes[1][r];
		const TownCell2 first = life_pixel_cell(in[0][0], in[0][1]);
		scene_.u16(0x46 + 4 * j) = uint16_t(first[0]);
		scene_.u16(0x4E + 4 * j) = uint16_t(first[1]);
		uint8_t dir;
		if (in[1][0] > in[0][0]) {
			dir = in[1][1] > in[0][1] ? kSE : kNE;
		} else {
			dir = in[1][1] > in[0][1] ? kSW : kNW;
		}
		scene_.u8(0x74 + j) = dir;
		int x = first[0];
		int y = first[1];
		int32_t best = 0x7FFFFFFF;
		if (siege_path_ahead(x, y, dir)) {
			for (;;) {
				cell_step(x, y, dir);
				const int dx = x - int(scene_.u16(0x5C2 + 2 * j));
				const int dy = y - int(scene_.u16(0x5C6 + 2 * j));
				const int32_t d = dy * dy + dx * dx;
				if (d > best) {
					break;
				}
				best = d;
				if (!siege_path_ahead(x, y, dir)) {
					break;
				}
			}
		}
		scene_.u16(0x56 + 4 * j) = uint16_t(x);
		scene_.u16(0x5E + 4 * j) = uint16_t(y);
		cell_step(x, y, uint8_t(dir - 0x40));
		scene_.u16(0x58 + 4 * j) = uint16_t(x);
		scene_.u16(0x60 + 4 * j) = uint16_t(y);
	}
}

// @fn 0x630640: the retreat's point ([+0x3E], [+0x40]): from the first point of the `.nodes` tag 3 line, walked along its
// first way (a diagonal, to its second point) while the army may walk there, then on until it may (0x62B410).
void TownLife::siege_retreat_point() {
	if (town_.nodes.size() <= 3 || town_.nodes[3].empty() || town_.nodes[3][0].size() < 2) {
		return;
	}
	const TownPath& line = town_.nodes[3][0];
	uint8_t dir;
	if (line[1][0] > line[0][0]) {
		dir = line[1][1] > line[0][1] ? kSE : kNE;
	} else {
		dir = line[1][1] > line[0][1] ? kSW : kNW;
	}
	const TownCell2 c = life_pixel_cell(line[0][0], line[0][1]);
	int x = c[0];
	int y = c[1];
	int guard = 0;
	while (siege_walkable(x, y, false) && guard++ < 512) {
		cell_step(x, y, dir);
	}
	if (!siege_walkable(x, y, false)) {
		while (!siege_walkable(x, y, false) && guard++ < 1024) {
			cell_step(x, y, dir);
		}
	}
	scene_.u16(0x3E) = uint16_t(x);
	scene_.u16(0x40) = uint16_t(y);
}

namespace {

uint32_t effect_ms(const LcrAnim& a) {
	const uint32_t ms = a.fps ? 1000 / a.fps : 0;
	return ms ? ms : 1;
}

}  // namespace

// 0x590610 for an effect (class 0x12) → @fn 0x57A150: its look among those of its number's low byte (of the numbers
// 4..7, 0x40..0x43, 0x50, 0x80 the tents, 0xB0 the fire, 0xC7: of its size too, the number's second byte), at random
// among them; 48 pixels lower for 0x24, 0x30, 0x11 and 0xB0, 11 for 0x81 (so it is drawn before what it stands for;
// drawn as much higher); [+0x2E] the number's third byte when its number has the bit 0x20 (drawn that much higher).
uint16_t TownLife::siege_effect(uint32_t number, int32_t x16, int32_t y16, uint8_t dir) {
	const uint8_t id = uint8_t(number);
	if (id == 0 || id == 2) {
		// (0x57A363: a splash's four ripples, at its point and the pixels left, up and up-left of it.)
		const int x = int16_t(x16 >> 16);
		const int y = int16_t(y16 >> 16);
		for (const std::array<int, 2>& at : {std::array<int, 2>{x, y}, {x - 1, y}, {x, y - 1}, {x - 1, y - 1}}) {
			ripple_drops_.push_back(at);
		}
	}
	const bool by_size = (id >= 4 && id <= 7) || (id >= 0x40 && id <= 0x43) || id == 0x50 || id == 0x80 ||
		id == 0xB0 || id == 0xC7;
	const uint8_t size = uint8_t(number >> 8);
	const LcrAnim* look = nullptr;
	uint32_t found = 0;
	for (const LcrAnim* l : effect_looks) {
		if (!l || l->params.empty() || uint8_t(l->params[0]) != id || (by_size && l->variant != size)) {
			continue;
		}
		++found;
		if (found == 1 || uint32_t(rand()) % found == 0) {
			look = l;
			if (!animations()) {
				break;  // (0x57A211: without the view's animations the first that fits.)
			}
		}
	}
	if (!look || look->directions.empty()) {
		return 0;
	}
	Creature c;
	c.cls = 0x12;
	c.mode = (id & 0x40) != 0 ? 13 : 20;  // (0x57A354: an effect whose number has 0x40 in the water list, flat.)
	c.look = look;
	c.id = new_id();
	c.number = number;
	c.effect = id;
	c.x = x16;
	c.y = y16;
	if (id == 0x24 || id == 0x30 || id == 0x11 || id == 0xB0) {
		c.y = int32_t(uint32_t(c.y) + 0x300000u);
	} else if (id == 0x81) {
		c.y = int32_t(uint32_t(c.y) + 0xB0000u);
	}
	c.dir = dir;
	c.rise = (id & 0x20) ? uint16_t(number >> 16) : 0;
	c.alpha = 0xFF;
	c.frame = anim_start(c, 2);
	c.frame_due = now_ + effect_ms(*look);
	if (c.mode != 13) {
		place(c);  // (One of the water list has no cells: drawn there alone, not among the strips too.)
	}
	made_.push_back(std::move(c));
	return made_.back().id;
}

// @fn 0x57AF40: an effect's fade (its alpha's speed in 1000ths a ms, after `delay` ms); fading in, from alpha 1.
void TownLife::siege_fade(uint16_t id, uint32_t delay, int32_t speed) {
	Creature* c = creature(id);
	if (!c) {
		return;
	}
	c->fade_speed = speed;
	c->fade_delay = delay;
	if (speed > 0) {
		c->alpha = 1;
	}
}

// A siege's effect among the strips: its fade (gone at alpha 0), its frames (0x57A8C0; the tents' one frame, the fire's
// loop).
bool TownLife::siege_effect_step(Creature& c) {
	const uint8_t old = c.frame;
	if (!water_effect_step(c)) {
		return false;
	}
	const int32_t was_x = c.x >> 16;
	const int32_t was_y = c.y >> 16;
	if (c.move_x != 0 || c.move_y != 0) {
		// 0x57AA36: moved by its motion · the frame's ms (a trebuchet's smoke with the port's wind).
		c.x = int32_t(uint32_t(c.x) + uint32_t(c.move_x) * raw_elapsed_);
		c.y = int32_t(uint32_t(c.y) + uint32_t(c.move_y) * raw_elapsed_);
	}
	if (c.frame != old || (c.x >> 16) != was_x || (c.y >> 16) != was_y) {
		place(c);  // (0x57AC9F..: its strips again at a new frame or pixel.)
	}
	if (c.frame == 0x14 && old != 0x14 && c.effect >= 0x28 && c.effect <= 0x2A && siege_w_.present) {
		// 0x57AAB1: a pitch pot at its frame 20, the pitch reaching the ladder: its carrier's (among the town's soldiers
		// of its kind) 0x561F60.
		static const uint32_t kCounts[3] = {0x1006, 0x1008, 0x100A};
		static const uint32_t kLists[3] = {0x410, 0x80C, 0xC08};
		const uint32_t k = uint32_t(c.effect - 0x28);
		const uint16_t n = siege_view_.u16(kCounts[k]);
		for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
			const Creature* o = creature(uint16_t(siege_view_.u32(kLists[k] + 4 * uint32_t(i))));
			if (o && o->carried == c.id) {
				pitch_hit(*o);
				break;
			}
		}
	}
	return true;
}

// @fn 0x590610 (a creature made: its class by the factory 0x557D10, its number, its start) for the siege's soldiers
// and the trebuchet, the ram: the class's +0x40 at the pixel (x, y).
//   Soldiers (8, 9, 0xA, 0xB: @fn 0x5777B0, @fn 0x5673E0, @fn 0x5623B0, @fn 0x572A90, their starts): a look of the kind the number's third byte asks
//   (0 the army's, 1 the town's `_blau`, 2 the swordsman's sack; a swordsman's of 3 and more a patrol of the army,
//   [+0x88], its road's watch [+0x89] = that − 3, the army's look), the first of them or one at random; then @fn 0x55E620 (the soldiers' common start):
//   the walk (2) from its first frame, its cell marked in the army's grid (0x630CC0: 2 a swordsman, 1 the others, 4 the
//   ladder soldier), the number's bit 7 a soldier of the town ([+0x59]); facing `dir` (the town's ones by the gate), its
//   place's offset ([+0x82] −3..3, [+0x84] −2..2) and pace ([+0x86] 116..140) at random. The ladder soldier (0x20,
//   @fn 0x570F70, its start): a look at random; at the gate's flank (the number's 0x100) facing the army's [+0x5D2] with its
//   ladder up (0x18). The prince (0x23, 0x56A700): a look at random.
//   His squire (class 0x24, `knappe.lcr`): the game never makes one: no call to 0x590610 nor to the creature factory
//   0x557D10 asks for the class 0x24 (only the class's prototype made at load to read its LCR, 0x5899C8).
//   @fn 0x56F050: the squire's class reader (knappe.lcr's looks into *0x6E2D8C, *0x6E2D90): load_people's people[0x24].
//   @skip 0x56F0B0: the squire's start (the prince's 0x56A700 with his looks): never made.
//   @skip 0x56F1A0: the squire's step (the prince's 0x56A7F0, and a puff of dust, the effect 8 fading, at his
//   sequences 2 and 5 where he stands): never made.
//   @skip 0x56F410: the squire's +0x58 (keeping within 680 pixels of the army's prince, [+0x218]): never made.
//   @skip 0x56F170: the squire's +0x44 (0x55E250 with his look): never made.
//   @skip 0x56F7C0: the squire's +0x8 (0x55E0E0, his strips): never made.
//   @skip 0x56F800: the squire's +0xC (0x55E070, his shadow): never made.
//   @skip 0x56F850: the squire's +0x4C (his look): never made.
//   @skip 0x56EEF0: the squire's constructor (by the factory, only the prototype): nothing kept of it.
//   @skip 0x56EF60: the squire's destructor: nothing kept of it.
//   @skip 0x56F870: the squire's deleting destructor (+0x0): nothing kept of it.
//   @skip 0x56EFF0: the squire's looks freed (+0x4, at the end): the viewer's looks are its own.
//   The trebuchet (0x15, 0x564810) and the ram (0x16, 0x5740F0): a look at random, between its road's ends (the
//   number's second byte: its road in's first point and its road out's last, 11 pixels lower).
// @fn 0x564810: a trebuchet started: on its road to its second point, its four cells in the army's grid, its step's
// time 0x3AB20 / its look's speed.
// @fn 0x5740F0: the ram started, the same (its cells 0x10).
uint16_t TownLife::siege_make(int cls, uint32_t number, int x, int y, uint8_t dir) {
	const std::vector<const LcrAnim*>& looks = people[size_t(cls)];
	if (looks.empty()) {
		return 0;
	}
	Creature c;
	c.cls = cls;
	c.number = number;
	c.id = new_id();
	c.x = x << 16;
	c.y = y << 16;
	c.dir = dir;
	if (cls == 0x19) {
		return gate_make(number, x, y, dir);
	}
	if (cls == 0x15 || cls == 0x16) {
		c.mode = 19;
		c.look = looks[size_t(rand()) % looks.size()];
		const size_t road = (number >> 8) & 0xFF;
		c.road = uint8_t(road);
		if (town_.nodes.size() > 2 && road < town_.nodes[1].size() && road < town_.nodes[2].size() &&
			!town_.nodes[1][road].empty() && !town_.nodes[2][road].empty()) {
			const TownCell2 in = town_.nodes[1][road][0];
			const TownCell2 out = town_.nodes[2][road].back();
			c.x = (in[0] + out[0]) << 15;
			c.y = (in[1] + out[1] + 0x16) << 15;
		}
		c.frame = anim_start(c, 2);
		c.ammo = 0xFFFF;
		{
			// 0x564810's and 0x5740F0's rest: on its road to its second point (0x565D70, 0x575560), facing its way; its
			// cell and its four in the army's grid (8 a trebuchet, 0x10 the ram); its step's time 0x3AB20 / its look's
			// speed ms.
			c.phase = 0;
			c.road_point = 1;
			engine_road_way(c, c.px(), c.py());
			c.dir = c.heading;
			const TownCell2 at = life_pixel_cell(c.px(), c.py());
			c.cell_x = uint16_t(at[0]);
			c.cell_y = uint16_t(at[1]);
			engine_marks(at[0], at[1], cls == 0x15 ? 8 : 0x10, true);
			c.done = 0;
			c.total = uint16_t(0x3AB20u / (c.look->speed ? c.look->speed : 1));
			c.until = 0;
			c.catching = false;
			c.smoke_due = 0xFFFFFFFF;
			c.fire = 0;
		}
		place(c);
		made_.push_back(std::move(c));
		return made_.back().id;
	}
	c.mode = 18;
	uint8_t mark = 1;
	uint8_t kind = 0;
	uint8_t a60 = 0;
	if (cls == 0x20) {
		c.look_index = uint8_t(uint32_t(rand()) % looks.size());
		c.look = looks[c.look_index];
		mark = 4;
		a60 = 1;
		c.town_side = false;
	} else if (cls == 0x23 || cls == 0x24) {
		uint32_t n = 0;
		for (size_t i = 0; i < looks.size(); ++i) {
			++n;
			if (n == 1 || uint32_t(rand()) % n == 0) {
				c.look_index = uint8_t(i);
			}
		}
		c.look = looks[c.look_index];
		c.town_side = ((number >> 7) & 1) != 0;
	} else {
		uint32_t want = number >> 16;
		if (cls == 8) {
			mark = 2;
			if (want > 2) {
				c.patrol = true;
				c.patrol_k = uint8_t(want - 3);
				want = 0;
			}
		}
		// None of the kind: the swordsman (0x57786A) looks again for the army's, the shooters take the first look.
		bool any = false;
		for (int round = 0; round < 2 && !any; ++round) {
			uint32_t n = 0;
			for (size_t i = 0; i < looks.size(); ++i) {
				const uint32_t k = looks[i]->params.empty() ? 0 : looks[i]->params[0];
				if (k != (want & 0xFFFF)) {
					continue;
				}
				++n;
				if (n == 1 || uint32_t(rand()) % n == 0) {
					c.look_index = uint8_t(i);
					any = true;
				}
			}
			if (cls != 8) {
				break;
			}
			want = 0;
		}
		if (!any && cls == 8) {
			return 0;
		}
		c.look = looks[c.look_index];
		kind = uint8_t(c.look->params.empty() ? 0 : c.look->params[0]);
		c.town_side = ((number >> 7) & 1) != 0;
	}
	// 0x55E620.
	c.look_kind = kind;
	c.s60 = a60;
	c.frame = anim_start(c, 2);
	const TownCell2 cell = life_pixel_cell(c.px(), c.py());
	if (siege_attacking() && !siege_marks_.empty() && map_.in(cell[0], cell[1])) {
		siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] |= mark;  // 0x630CC0
	}
	c.cell_x = uint16_t(cell[0]);
	c.cell_y = uint16_t(cell[1]);
	if (c.town_side) {
		// 0x55E6E6: a soldier of the town on the walls. With the army attacking, the gate's side it is on (north of the
		// army's gate cell or level with it the first gate, else the second) and facing along the walls away from it by
		// the attacked gate's kind (0x38 the other way round); without, the first gate and a diagonal at random that the
		// walls go on in. Linked first into its gate's list, meaning to stand 2 steps out (those after it pushed on).
		c.s5a = 0;
		const BuildingRecord* g =
			siege_on() ? siege_w_.record(army().u32(0x244 + 4 * size_t(army().u8(0x6D)))) : nullptr;
		if (siege_on() && g) {
			const bool other = g->type == 0x38;
			if (uint32_t(cell[1]) <= army().u16(0xA)) {
				c.gate = 0;
				c.dir = other ? kNW : kNE;
			} else {
				c.gate = 1;
				c.dir = other ? kSE : kSW;
			}
		} else if (!siege_on()) {
			c.gate = 0;
			c.dir = uint8_t(((rand() & 3) << 6) + 0x20);
			if (!wall_way(cell[0], cell[1], c.dir)) {
				for (int k = 1; k <= 4; ++k) {
					c.dir = uint8_t(c.dir + 0x40);
					if (k == 4 || wall_way(cell[0], cell[1], c.dir)) {
						break;
					}
				}
			}
		}
		// (With the army attacking but no gate record, 0x51F1F0's null: the game would read [+0x3] of it.)
		const uint32_t head = 0xC + 4 * uint32_t(c.gate);
		c.next_id = uint16_t(siege_view_.u32(head));
		siege_view_.u32(head) = c.id;
		c.s79 = c.dir;
		if (c.s7a != 2) {
			c.s7a = 2;
			if (const Creature* n = creature(c.next_id); n && n->s7a <= 2) {
				queue_place(c.next_id, 3);
			}
		}
	}
	c.target = c.dir;
	if (c.patrol) {
		// 0x5778C7: its road's way, the other way round in a retreat.
		c.target = scene_.u8(0x74 + c.patrol_k / 2);
		if (army().u16(0x3A) != 0) {
			c.target = uint8_t(c.target + 0x80);
		}
	}
	c.street_first = true;
	c.off_x = int16_t(rand() % 7 - 3);
	c.off_y = int16_t(rand() % 5 - 2);
	c.pace = uint8_t(rand() % 25 + 0x74);
	if (cls == 0x20) {
		// 0x570FF1: the ladder soldier without a place's offset; one made at its flank up its ladder at once, facing the
		// army's way there, calling a climber (0x571DA0).
		c.off_x = 0;
		c.off_y = 0;
		if ((number & 0x100) != 0) {
			c.dir = army().u8(0x5D2);
			c.target = c.dir;
			c.frame = anim_start(c, 0x18);
			ladder_call(c);
			// Game bug: made up its ladder it never plays 0x96, which takes the cell's byte of one that walked there,
			// and keeps the 4 0x55E620 marked: no climber can step into its cell and none ever goes up; fixed behind
			// fix_game_bugs() (its cell left free, as one that walked there; roadmap «La escalera que nadie sube»).
			if (fix_game_bugs() && siege_attacking() && !siege_marks_.empty() && map_.in(cell[0], cell[1])) {
				siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] &= uint8_t(~4u);
			}
		}
	}
	place(c);
	made_.push_back(std::move(c));
	return made_.back().id;
}

// @fn 0x62DD70: the tents ([+0x5D4] at the camp's cells, then one at each other road's cell): each tent's four cells
// barred in the field (its cell, the one north-west of it and that one's north-east and south-east: 0x62BD50); shown,
// a tent (an effect 0x80 of the size 1 + (its index + the camp's tents) % 4) made where there is none, fading in
// (128ths… 0x100 a ms) while the army is still more than 64 ticks from its camp; not shown, each one fading out and
// forgotten.
void TownLife::siege_tents(bool shown) {
	const uint8_t camp = scene_.u8(0x5D4);
	for (uint32_t i = 0; i < uint32_t(camp) + 2; ++i) {
		int x;
		int y;
		if (i < camp) {
			x = scene_.u16(0x5AA + 2 * i);
			y = scene_.u16(0x5B6 + 2 * i);
		} else {
			x = scene_.u16(0x5C2 + 2 * (i - camp));
			y = scene_.u16(0x5C6 + 2 * (i - camp));
		}
		const int tx = x;
		const int ty = y;
		flow_bar(x, y);
		cell_step(x, y, kNW);
		flow_bar(x, y);
		cell_step(x, y, kNE);
		flow_bar(x, y);
		cell_step(x, y, kSE);
		flow_bar(x, y);
		uint32_t& tent = scene_.u32(0x5DC + 4 * i);
		if (shown) {
			if (tent == 0) {
				const TownCell2 p = life_cell_pixel(tx, ty);
				const uint32_t number = (((uint32_t(camp) + i) << 8) & 0x300) + 0x180;
				tent = siege_effect(number, p[0] << 16, p[1] << 16, kNE);
				const SiegeArmyMemory& a = army();
				if (tent != 0 && int(a.u16(0x42)) > int(a.u16(0x44)) - 0x40) {
					siege_fade(uint16_t(tent), 0, 0x100);
				}
			}
		} else {
			if (tent != 0) {
				siege_fade(uint16_t(tent), 0, -0x100);
			}
			tent = 0;
		}
	}
}

// @fn 0x593580: a cell free for a soldier: no object but a node or a spawner, no creature on it, the ground a street, its
// edge, a path, or grass.
bool TownLife::siege_cell_free(int x, int y, bool) {
	if (!map_.in(x, y)) {
		return false;
	}
	const int object = map_.object_at(x, y);
	if (object >= 0 && object != 0x30 && object != 0x31) {
		return false;
	}
	for (const std::vector<Creature>* list : {&creatures_, &made_}) {
		for (const Creature& o : *list) {
			for (const TownCell2& cell : o.cells) {
				if (cell[0] == x && cell[1] == y) {
					return false;
				}
			}
		}
	}
	const uint8_t ground = map_.ground_at(x, y);
	return ground == 0x10 || ground == 0x17 || ground == 0x18 || ground == 0x28;
}

// @fn 0x62F290 (`sword` its third argument, `second` its fourth: 0 from the ranks): a place for a soldier of the army:
// reached by the field (its distance's half never 0xFFFF: a game slip, only the field's having it counts; behind
// fix_game_bugs() not a barred cell either, 0xFFFF: a tent's); with the
// fourth argument, inside the town unless the army is beaten; while collecting the ransom, a gate given, inside the
// town; else outside the town, and, the target the gate, 8 or more from it in the field (and 12 for a swordsman),
// unless the army is beaten (a swordsman then anywhere); more than 25 cells from the gate, or not on a path.
bool TownLife::siege_place_ok(int x, int y, bool sword, bool second) {
	const SiegeArmyMemory& a = army();
	if (scene_.u8(0x77) == 0 || !map_.in(x, y)) {
		return false;
	}
	if (siege_distance(x, y) == 0xFFFF && flow_at(x, y) == 0) {
		return false;
	}
	if (fix_game_bugs() && flow_at(x, y) == 0xFFFF) {
		return false;
	}
	if (second) {
		return a.u8(0x78) != 0 || map_.inside(x, y);
	}
	if (a.u16(0x3C) != 0) {
		if (a.u16(0x8) == 0xFFFF) {
			return true;
		}
		return map_.inside(x, y);
	}
	if (map_.inside(x, y)) {
		return false;
	}
	if (scene_.u16(0x10) == a.u16(0x8) && scene_.u16(0x12) == a.u16(0xA)) {
		if (a.u8(0x78) != 0 && sword) {
			return true;
		}
		if (scene_.u8(0x77) != 0 && map_.in(x, y)) {
			if (siege_distance(x, y) < 8) {
				return false;
			}
		}
	}
	if (scene_.u8(0x77) != 0 && map_.in(x, y)) {
		if (siege_distance(x, y) < 0xC && sword) {
			return false;
		}
	}
	if (cell_distance(int(int16_t(a.u16(0x8))), int(int16_t(a.u16(0xA))), x, y) > 0x19) {
		return true;
	}
	return map_.ground_at(x, y) != kPathClass;
}

namespace {

// The ranks' spiral (0x62D170): after each try, a step on its way round, a quarter turn at each side's end, and a
// step south-west to the next round after its west side ([esp+0x18] the way, [esp+0x14] the round, [esp+0x13] the
// steps of this side).
struct Spiral {
	int x = 0;
	int y = 0;
	uint8_t dir = 0;
	uint8_t round = 0;
	uint8_t steps = 0;
	void next() {
		if (steps < round) {
			cell_step(x, y, dir);
			++steps;
		} else if (dir < 0xC0 && round > 0) {
			dir = uint8_t(dir + 0x40);
			cell_step(x, y, dir);
			steps = 1;
		} else {
			dir = 0xC0;
		}
		if (dir == 0xC0 && steps == round) {
			cell_step(x, y, kSW);
			++round;
			dir = 0;
			steps = 0;
		}
	}
};

}  // namespace

// @fn 0x62D170: the army's ranks round (x, y): the two ladder soldiers at the gate's flanks once arrived and attacking
// (0x20, numbered 0x100 / 0x180 + the town, facing [+0x5D2]); then, round after round of a spiral from (x, y) while
// any is still to be placed (at most 100 rounds), one of each kind on its own cell: with `all` the swordsmen up to
// the troops [+0x21E] (numbered 0x20000 + the town while the ransom was paid within 0x1B80 ticks and the army goes or
// collects: the sacks), the bowmen [+0x222], crossbowmen [+0x226] and musketeers [+0x22A]; the ladder soldiers not at
// the flanks (two, 0x80 · k + the town); the prince when the army is a prince's ([+0x61C]); each where the field
// reaches, the cell free (0x593580) and the army may stand (0x62F290); last, without a retreat, the four soldiers
// watching the other roads (0x30000 + 0x10000 · k: at their roads' ends while arriving, their watch points after).
void TownLife::siege_ranks(int x0, int y0, bool all) {
	const SiegeArmyMemory& a = army();
	const uint8_t town = uint8_t(siege_w_.town);
	bool sacks = false;
	if (a.u16(0x3A) != 0 || a.u16(0x3C) != 0) {
		sacks = siege_w_.ransom_tick + 0x1B80 > siege_w_.tick;
	}
	uint8_t ladders = 0;
	if (a.u16(0x42) == 0 && a.u8(0x78) == 0 && a.u16(0x8) != 0xFFFF) {
		ladders = 2;
		for (uint32_t k = 0; k < 2; ++k) {
			const TownCell2 p = life_cell_pixel(a.u16(0x5CA + 2 * k), a.u16(0x5CE + 2 * k));
			scene_.u32(0x210 + 4 * k) = siege_make(0x20, 0x100 + 0x80 * k + town, p[0], p[1], a.u8(0x5D2));
		}
	}
	Spiral sp;
	sp.x = x0;
	sp.y = y0;
	auto try_place = [&](int cls, uint32_t number, bool sword) -> uint16_t {
		if (!map_.in(sp.x, sp.y) || flow_at(sp.x, sp.y) == 0xFFFF) {
			return 0;
		}
		if (!siege_cell_free(sp.x, sp.y, true) || !siege_place_ok(sp.x, sp.y, sword, false)) {
			return 0;
		}
		const TownCell2 p = life_cell_pixel(sp.x, sp.y);
		return siege_make(cls, number, p[0], p[1], kNE);
	};
	static const uint32_t kCounts[4] = {0x21E, 0x222, 0x226, 0x22A};
	static const uint32_t kLists[4] = {0x7C, 0x11C, 0x174, 0x1BC};
	static const int kClasses[4] = {8, 9, 0xA, 0xB};
	bool more = true;
	while (sp.round <= 0x64 && more) {
		more = false;
		for (uint32_t k = 0; k < 4; ++k) {
			if (!all || scene_.u16(0x18 + 2 * k) >= a.u16(kCounts[k])) {
				continue;
			}
			more = true;
			const uint32_t number = k == 0 && sacks ? 0x20000u + town : uint32_t(town);
			const uint16_t id = try_place(kClasses[k], number, k == 0);
			if (id != 0) {
				const uint16_t n = scene_.u16(0x18 + 2 * k);
				if (kLists[k] + 4 * size_t(n) < (k == 3 ? 0x1F8u : kLists[k + 1])) {
					scene_.u32(kLists[k] + 4 * size_t(n)) = id;
				}
				scene_.u16(0x18 + 2 * k) = uint16_t(n + 1);
			}
			sp.next();
		}
		if (ladders < 2 && a.u16(0x8) != 0xFFFF) {
			more = true;
			const uint16_t id = try_place(0x20, uint32_t(town) + (uint32_t(ladders) << 7), false);
			if (id != 0) {
				scene_.u32(0x210 + 4 * size_t(ladders)) = id;
				++ladders;
			}
			sp.next();
		}
		if (a.u8(0x61C) != 0 && scene_.u32(0x218) == 0) {
			more = true;
			const uint16_t id = try_place(0x23, town, false);
			if (id != 0) {
				scene_.u32(0x218) = id;
			}
			sp.next();
		}
	}
	if (a.u16(0x3A) != 0) {
		return;
	}
	for (uint32_t k = 0; k < 4; ++k) {
		int cx;
		int cy;
		if (a.u16(0x42) > a.u16(0x44)) {
			cx = scene_.u16(0x46 + 2 * k);
			cy = scene_.u16(0x4E + 2 * k);
		} else {
			cx = scene_.u16(0x56 + 2 * k);
			cy = scene_.u16(0x5E + 2 * k);
		}
		const TownCell2 p = life_cell_pixel(cx, cy);
		scene_.u32(0x608 + 4 * k) = siege_make(8, 0x30000u + 0x10000u * k + town, p[0], p[1], kNE);
	}
}

namespace {

// (b − a) · f / 0x10000 + a, f in 16.16 (the scene's lerps: rounded towards 0).
int lerp(int a, int b, int32_t f) {
	return int(int32_t(int64_t(b - a) * f / 0x10000)) + a;
}

}  // namespace

// @fn 0x62C730: the scene built (once, [+0x7A]; [+0x618] the tick) at the army's state: its road and tents, the other
// roads' points, the retreat's point, the army's grid ([+0x70]), the gate's place (0x632780: the engine's, read), the
// ram (0x16) when it attacks with ammunition; then by its state the field's target and seeds, the tents and the ranks
// placed along their way: arriving on the road (by [+0x42] between [+0x66] and [+0x44], to the camp's middle; the
// tents shown once there), with its groups (to the next group's building), the last stretch (to the gate's flank),
// retreating (from the gate to the road's start, then to the retreat's point), collecting the ransom, or attacking
// (15/16 of the way from the road's start to the gate); the town's swordsmen round the gate in the last stretch and the
// attack, after the army in a retreat (0x6307B0); the town's shooters on the walls (0x6311E0) and the gates' lists
// (0x631120), and the gates themselves (0x630A80, class 0x19).
void TownLife::siege_build() {
	const SiegeArmyMemory& a = army();
	scene_.u8(0x7A) = 1;
	scene_.u32(0x618) = siege_w_.tick;
	// @fn 0x598150: the citizens coming in or leaving by the roads (the view's lists: those leaving counted as coming
	// in) hurry in (0x55C4A0, flee_road).
	for (Creature& c : creatures_) {
		if (c.group >= 0 && c.group < 4 && (c.mode == 1 || c.mode == 2)) {
			flee_road(c);
		}
	}
	uint16_t sx = scene_.u16(0x36);
	uint16_t sy = scene_.u16(0x38);
	siege_road(sx, sy);
	scene_.u16(0x36) = sx;
	scene_.u16(0x38) = sy;
	scene_.u8(0x5D4) = a.u8(0x5D4);
	scene_.u8(0x578) = a.u8(0x578);
	tower_due_.fill(0);
	siege_tent_cells();
	siege_side_roads();
	siege_retreat_point();
	if (siege_marks_.empty()) {
		siege_marks_.assign(size_t(map_.width) * size_t(map_.height), 0);
	}
	const uint8_t town = uint8_t(siege_w_.town);
	if (a.u16(0x8) != 0xFFFF && a.u16(0x3A) == 0 && a.u32(0x4) != 0) {
		scene_.u32(0x574) = siege_make(0x16, (uint32_t(scene_.u8(0x76)) << 8) + town, 0, 0, kNE);
	}
	const uint32_t ms = ms_per_tick_;
	auto set_ram_time = [&](uint32_t v) {
		scene_.u32(0x58C) = v;
		if (Creature* ram = creature(uint16_t(scene_.u32(0x574)))) {
			ram->until = v;
		}
	};
	auto seed_at = [&](uint16_t x, uint16_t y) {
		// 0x62BE90 at another cell, the target kept.
		if (!map_.in(x, y)) {
			return;
		}
		const uint16_t tx = scene_.u16(0x10);
		const uint16_t ty = scene_.u16(0x12);
		scene_.u16(0x10) = x;
		scene_.u16(0x12) = y;
		flow_seed(false);
		scene_.u16(0x10) = tx;
		scene_.u16(0x12) = ty;
	};
	if (a.u16(0x42) != 0) {
		// 0x62C927: arriving, the ransom's countdown zeroed (0 already then), given back to the engine.
		siege_w_.army.u16(0x3C) = 0;
		siege_writes_.ransom_zeroed = true;
		set_ram_time(uint32_t(a.u16(0x66) - a.u16(0x42)) * ms);
		if (a.u16(0x42) > a.u16(0x44)) {
			int32_t f = int32_t((int32_t(a.u16(0x44)) - int32_t(a.u16(0x42))) << 17) /
					int32_t(a.u16(0x66) - a.u16(0x44)) +
				0x20000;
			flow_target(scene_.u16(0x14), scene_.u16(0x16), false);
			seed_at(uint16_t(scene_.u16(0x14) + 1), scene_.u16(0x16));
			seed_at(uint16_t(scene_.u16(0x14) - 1), scene_.u16(0x16));
			seed_at(a.u16(0xC), a.u16(0xE));
			if (f >= 0x10000) {
				f = 0x10000;
				siege_tents(true);
			} else {
				siege_tents(false);
			}
			siege_ranks(lerp(scene_.u16(0x36), scene_.u16(0x10), f), lerp(scene_.u16(0x38), scene_.u16(0x12), f), true);
		} else if (a.u8(0x6F) != 0xFF) {
			const uint32_t g = a.u8(0x6F);
			const int32_t at = a.u16(0x254 + 8 * g);
			const int32_t f = int32_t((at - int32_t(a.u16(0x42))) << 16) / (int32_t(a.u16(0x66)) - at) + 0x10000;
			const BuildingRecord* r = siege_w_.record(a.u32(0x258 + 8 * g));
			if (r) {
				flow_target(r->x, r->y, true);
			}
			seed_at(a.u16(0xC), a.u16(0xE));
			siege_tents(true);
			siege_ranks(lerp(scene_.u16(0x36), scene_.u16(0x10), f), lerp(scene_.u16(0x38), scene_.u16(0x12), f), true);
		} else {
			int32_t f = 0x10000 - int32_t(uint32_t(a.u16(0x42)) << 16) / int32_t(a.u16(0x66));
			if (f > 0xF000) {
				f = 0xF000;
			}
			flow_target(a.u16(0x5CA), a.u16(0x5CE), false);
			seed_at(a.u16(0x5CC), a.u16(0x5D0));
			seed_at(a.u16(0xC), a.u16(0xE));
			siege_tents(true);
			town_swordsmen(a.u16(0x8), a.u16(0xA));
			siege_ranks(lerp(scene_.u16(0x36), scene_.u16(0x10), f), lerp(scene_.u16(0x38), scene_.u16(0x12), f), true);
		}
	} else if (a.u16(0x3A) != 0) {
		if (a.u16(0x3A) >= a.u16(0x6A)) {
			const int32_t f =
				int32_t((int32_t(a.u16(0x6A)) - int32_t(a.u16(0x3A))) << 16) / int32_t(a.u16(0x6A)) + 0x10000;
			flow_target(scene_.u16(0x36), scene_.u16(0x38), false);
			siege_tents(true);
			if (a.u16(0x8) != 0xFFFF) {
				siege_ranks(lerp(a.u16(0x8), scene_.u16(0x36), f), lerp(a.u16(0xA), scene_.u16(0x38), f), true);
				// The town's swordsmen after them, from inside the gate ([+0xC], [+0xE]).
				town_swordsmen(lerp(a.u16(0xC), scene_.u16(0x36), f), lerp(a.u16(0xE), scene_.u16(0x38), f));
			}
		} else {
			// Past the road's start: the town's swordsmen on their way to the retreat's point (0x62CE5D: not the army's
			// ranks).
			const int32_t f = int32_t(uint32_t(a.u16(0x3A)) << 16) / int32_t(a.u16(0x6A));
			flow_target(scene_.u16(0x3E), scene_.u16(0x40), false);
			town_swordsmen(lerp(scene_.u16(0x3E), scene_.u16(0x36), f), lerp(scene_.u16(0x40), scene_.u16(0x38), f));
		}
	} else if (a.u16(0x3C) != 0) {
		const uint32_t half = uint32_t(a.u16(0x68)) >> 1;
		if (a.u16(0x3C) >= half) {
			if (int32_t(a.u16(0x3C)) - 0x100 <= int32_t(half)) {
				flow_target(scene_.u16(0x3E), scene_.u16(0x40), false);
				siege_tents(true);
				siege_ranks(scene_.u16(0x3E), scene_.u16(0x40), false);
			} else {
				const int32_t f =
					int32_t((int32_t(a.u16(0x68)) - int32_t(a.u16(0x3C)) - 0x100) << 16) / int32_t(half);
				flow_target(scene_.u16(0x3E), scene_.u16(0x40), false);
				siege_tents(true);
				const int fx = a.u16(0x8) == 0xFFFF ? scene_.u16(0x36) : a.u16(0x8);
				const int fy = a.u16(0x8) == 0xFFFF ? scene_.u16(0x38) : a.u16(0xA);
				siege_ranks(lerp(fx, scene_.u16(0x3E), f), lerp(fy, scene_.u16(0x40), f), true);
			}
		} else {
			const int32_t f = int32_t(uint32_t(a.u16(0x3C)) << 16) / int32_t(half);
			flow_target(scene_.u16(0x36), scene_.u16(0x38), false);
			siege_tents(true);
			const int fx = a.u16(0x8) == 0xFFFF ? scene_.u16(0x36) : a.u16(0x8);
			const int fy = a.u16(0x8) == 0xFFFF ? scene_.u16(0x38) : a.u16(0xA);
			siege_ranks(lerp(fx, scene_.u16(0x3E), f), lerp(fy, scene_.u16(0x40), f), true);
		}
		set_ram_time(uint32_t(a.u16(0x3C)) * ms);
	} else {
		set_ram_time(uint32_t(a.u16(0x66)) * ms * 2);
		if (a.u8(0x78) != 0) {
			flow_target(a.u16(0x8), a.u16(0xA), false);
		} else {
			flow_target(a.u16(0x5CA), a.u16(0x5CE), false);
			seed_at(a.u16(0x5CC), a.u16(0x5D0));
			seed_at(a.u16(0xC), a.u16(0xE));
		}
		siege_tents(true);
		town_swordsmen(a.u16(0x8), a.u16(0xA));
		const int x = scene_.u16(0x36) + int(int32_t((int32_t(a.u16(0x8)) - int32_t(scene_.u16(0x36))) * 15 << 12) / 0x10000);
		const int y = scene_.u16(0x38) + int(int32_t((int32_t(a.u16(0xA)) - int32_t(scene_.u16(0x38))) * 15 << 12) / 0x10000);
		siege_ranks(x, y, true);
	}
	// 0x62D12E: with the army attacking, the gates (0x630A80) and the town's shooters on the walls; then the gates'
	// lists linked again.
	if (siege_attacking()) {
		siege_gates();
		wall_shooters();
	}
	gates_relink();
}

// @fn 0x62F5A0: the scene taken away: with the town shown, its creatures (the watchers, the ladder soldiers, the prince,
// the soldiers, the trebuchets and what they carry, the ram, the town's soldiers, the tents) removed; the field and
// its queue freed, the target none, the counts 0, the grid freed.
void TownLife::siege_take_away(bool all) {
	if (scene_.u8(0x7A) == 0) {
		siege_view_ = GameMemory<0x1024>{};
		return;
	}
	scene_.u8(0x7A) = 0;
	if (all) {
		std::vector<uint16_t> gone;
		for (uint32_t off = 0x7C; off < 0x218; off += 4) {
			gone.push_back(uint16_t(scene_.u32(off)));
		}
		for (uint32_t off : {0x218u, 0x574u, 0x628u}) {
			gone.push_back(uint16_t(scene_.u32(off)));
		}
		for (uint32_t off = 0x5DC; off < 0x618; off += 4) {
			gone.push_back(uint16_t(scene_.u32(off)));
		}
		// 0x62F9A7..: with the army attacking or retreating, the citizens coming in or leaving by the roads (the view's
		// lists from [+0xC5B8 + 2·group], [+0xC5C0 + 2·group] + [+0xC5C8 + 2·group] of them) taken away.
		if (siege_attacking() || army().u16(0x3A) != 0) {
			for (const Creature& c : creatures_) {
				if (c.group >= 0 && c.group < 4 && (c.mode == 1 || c.mode == 2)) {
					gone.push_back(c.id);
				}
			}
		}
		// The town's soldiers (0x62F7AD..: its swordsmen and shooters by the siege object's lists).
		static const uint32_t kTownLists[4] = {0x14, 0x410, 0x80C, 0xC08};
		for (uint32_t k = 0; k < 4; ++k) {
			const uint16_t n = siege_view_.u16(0x1004 + 2 * k);
			for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
				gone.push_back(uint16_t(siege_view_.u32(kTownLists[k] + 4 * uint32_t(i))));
			}
		}
		for (uint16_t id : gone) {
			if (id != 0) {
				remove_creature(id);
			}
		}
	}
	const uint8_t keep_76 = scene_.u8(0x76);
	scene_ = SiegeScene{};
	scene_.u8(0x76) = keep_76;
	scene_.u16(0x10) = 0xFFFF;
	scene_.u16(0x12) = 0xFFFF;
	siege_view_ = GameMemory<0x1024>{};
	flow_.clear();
	flow_nodes_.clear();
	siege_marks_.clear();
}

// The town's soldiers (the defenders; README «Part 9, batch 4»): its swordsmen (the watch) round a cell, its
// shooters along the walls from the gates and out of them, each shooter in its gate's list ([+0xC], [+0x10] by
// their [+0x5C]) with how many steps out it stands ([+0x5A]) and means to ([+0x7A]).

// @fn 0x561080: from (x, y) a step in `dir` (two for the north-east and the north-west) lands on a piece of the walls
// (the object's class 0x29, 0x2E or 0x2F).
bool TownLife::wall_way(int x, int y, uint8_t dir) const {
	cell_step(x, y, dir);
	if (dir == kNE || dir == kNW) {
		cell_step(x, y, dir);
	}
	const int o = map_.object_at(x, y);
	return map_.in(x, y) && (o == 0x29 || o == 0x2E || o == 0x2F);
}

// @fn 0x561280: a cell on the map without a piece of the walls (0x29; a gate's piece 0x2F only off a street, its edge or
// a path).
bool TownLife::wall_clear(int x, int y) const {
	if (!map_.in(x, y)) {
		return false;
	}
	const int o = map_.object_at(x, y);
	if (o == 0x29) {
		return false;
	}
	if (o == kGateClass) {
		const uint8_t g = map_.ground_at(x, y);
		return g != kPathClass && g != 0x10 && g != 0x17;
	}
	return true;
}

// @fn 0x561140 (the shooters' +0x60): with `screen`, within the view and its margins (50 pixels across, 100 down); and a
// town's one on the walls with the cells beside it clear of them: from 7 pixels above it 9 out (east with its way
// along the walls north-east or south-west, then that cell's south-west neighbour; else west, then the south-east
// one).
bool TownLife::wall_shows(const Creature& c, bool screen) const {
	if (c.cls == 8 && c.foe != 0) {
		// The swordsman's +0x60 (@fn 0x579350): not while it and its foe fight each other.
		for (const std::vector<Creature>* list : {&creatures_, &made_}) {
			for (const Creature& o : *list) {
				if (o.id == c.foe && o.foe == c.id) {
					return false;
				}
			}
		}
	}
	if (screen) {
		const int px = c.px();
		const int py = c.py();
		if (px + 0x32 < view_[0] || py + 0x64 < view_[1] || px > view_[0] + view_[2] + 0x32 ||
			py > view_[1] + view_[3] + 0x64) {
			return false;
		}
	}
	if (!c.town_side) {
		return true;
	}
	const bool east = c.s79 == kNE || c.s79 == kSW;
	const TownCell2 cell = life_pixel_cell(c.px() + (east ? 9 : -9), c.py() - 7);
	if (!wall_clear(cell[0], cell[1])) {
		return false;
	}
	int x = cell[0];
	int y = cell[1];
	cell_step(x, y, east ? kSW : kSE);
	return wall_clear(x, y);
}

bool TownLife::soldier_shown(const Creature& c) const {
	if (c.mode == 19) {
		// @fn 0x5646D0: a trebuchet's shadow drawn, not while it catches up its way ([+0x60]).
		// @fn 0x5647C0: its strips put, not while it catches up.
		// @fn 0x573FB0: the ram's shadow, not while it catches up ([+0x30]).
		// @fn 0x5740A0: its strips, the same.
		return c.until == 0;
	}
	return c.mode != 18 || (c.carried == 0 && wall_shows(c, false));
}

// 0x55EB73..0x55EC4C: a piece of the walls standing near a town's soldier: along the town's list of the walls' records
// ([0x768], each record's next [+0x4] below [0x776]) one within 2 cells either way, finished ([+0x6] 0), not a tower
// (0x30, 0x31) and at full strength ([+0x2] = 0xFF less 0x5252F0's).
// (Part 10: a grid of the cells within 2 of such a piece, made again only when the list's pieces change: the first time
// it is asked for after the town's records are given again, siege_frame, the list walked once for a key of what it
// reads; a cell off the map walks the list.)
bool TownLife::walls_near(const Creature& c, int x, int y) const {
	(void)c;
	const uint8_t whole = uint8_t(0xFF - siege_w_.walls_level);
	if (map_.in(x, y)) {
		if (!walls_grid_ok_) {
			walls_grid_ok_ = true;
			uint64_t key = 0xCBF29CE484222325ull;
			auto add = [&](uint64_t v) { key = (key ^ v) * 0x100000001B3ull; };
			add(uint64_t(map_.width) << 32 | uint32_t(map_.height));
			add(uint64_t(whole));
			for (uint32_t i = siege_w_.walls_head, k = 0; i < siege_w_.record_count && k < 0x10000; ++k) {
				const BuildingRecord* r = siege_w_.record(i);
				if (!r) {
					break;
				}
				add(uint64_t(r->x) | uint64_t(r->y) << 8 | uint64_t(r->pending == 0) << 16 | uint64_t(r->type) << 24 |
					uint64_t(r->owner) << 32);
				i = r->next;
			}
			if (key == walls_key_ && walls_grid_.size() == size_t(map_.width) * size_t(map_.height)) {
				return walls_grid_[size_t(y) * size_t(map_.width) + size_t(x)] != 0;
			}
			walls_key_ = key;
			walls_grid_.assign(size_t(map_.width) * size_t(map_.height), 0);
			for (uint32_t i = siege_w_.walls_head, k = 0; i < siege_w_.record_count && k < 0x10000; ++k) {
				const BuildingRecord* r = siege_w_.record(i);
				if (!r) {
					break;
				}
				if (r->pending == 0 && r->type != 0x30 && r->type != 0x31 && r->owner == whole) {
					for (int cy = int(r->y) - 2; cy <= int(r->y) + 2; ++cy) {
						for (int cx = int(r->x) - 2; cx <= int(r->x) + 2; ++cx) {
							if (map_.in(cx, cy)) {
								walls_grid_[size_t(cy) * size_t(map_.width) + size_t(cx)] = 1;
							}
						}
					}
				}
				i = r->next;
			}
		}
		return walls_grid_[size_t(y) * size_t(map_.width) + size_t(x)] != 0;
	}
	for (uint32_t i = siege_w_.walls_head, k = 0; i < siege_w_.record_count && k < 0x10000; ++k) {
		const BuildingRecord* r = siege_w_.record(i);
		if (!r) {
			break;
		}
		if (std::abs(int(r->x) - x) < 3 && std::abs(int(r->y) - y) < 3 && r->pending == 0 && r->type != 0x30 &&
			r->type != 0x31 && r->owner == whole) {
			return true;
		}
		i = r->next;
	}
	return false;
}

// @fn 0x5614E0: a soldier of the town means to stand `v` steps out from its gate, and those after it in its list that
// mean to stand no farther one step more each (up to one that already does).
void TownLife::queue_place(uint16_t id, uint8_t v) {
	Creature* s = creature(id);
	while (s && s->s7a != v) {
		s->s7a = v;
		s = creature(s->next_id);
		if (!s || s->s7a > v) {
			return;
		}
		++v;
	}
}

// @fn 0x6307B0: the town's swordsmen (the watch, [+0x232]) round the cell (x, y) in the ranks' spiral (at most 100
// rounds), each on a cell the field reaches, free (0x593580) and where 0x62F290 lets a soldier of the town stand
// (inside the town unless the army is beaten): class 8 numbered 0x10000 + the town (the town's look), facing
// north-east, kept in the siege object's [+0x14] list (its count [+0x1004]). None while the army collects its ransom,
// nor in a retreat within 0x1B80 ticks of a ransom paid.
void TownLife::town_swordsmen(int x0, int y0) {
	const SiegeArmyMemory& a = army();
	if (a.u16(0x3A) != 0 && siege_w_.ransom_tick + 0x1B80 > siege_w_.tick) {
		return;
	}
	if (a.u16(0x3C) != 0) {
		return;
	}
	const uint8_t town = uint8_t(siege_w_.town);
	Spiral sp;
	sp.x = x0;
	sp.y = y0;
	bool more = true;
	while (sp.round <= 0x64 && more) {
		more = false;
		const uint16_t n = siege_view_.u16(0x1004);
		if (n < a.u16(0x232)) {
			more = true;
			if (map_.in(sp.x, sp.y) && flow_at(sp.x, sp.y) != 0xFFFF && siege_cell_free(sp.x, sp.y, true) &&
				siege_place_ok(sp.x, sp.y, true, true)) {
				const TownCell2 p = life_cell_pixel(sp.x, sp.y);
				const uint16_t id = siege_make(8, 0x10000u + town, p[0], p[1], kNE);
				if (n < 0xFF) {
					siege_view_.u32(0x14 + 4 * size_t(n)) = id;
				}
				siege_view_.u16(0x1004) = uint16_t(n + 1);
			}
		}
		sp.next();
	}
}

// @fn 0x6311E0: the town's shooters on the walls (the town's bowmen, crossbowmen and musketeers [0x999..0x99B] less those
// already out): half of them by each gate's side (its cell [+0x5A2] / [+0x5A6]; the first side the lesser half),
// along the walls from 3 steps out (the walls' way first north-west or north-east by the attacked gate's kind, south-
// east or south-west on the second side; a quarter turn where they turn; where they end no more, the steps going on),
// one a step: its kind at random by those left of each (class 9, 0xA or 0xB numbered 0x10080 + the town), kept in the
// siege object's lists ([+0x410], [+0x80C], [+0xC08], counts [+0x1006..+0x100A]) and counted at that side's gate
// ([+0x100E + side]).
void TownLife::wall_shooters() {
	const SiegeArmyMemory& a = army();
	if (a.u16(0x8) == 0xFFFF) {
		return;
	}
	const std::array<uint8_t, 4>& t = siege_w_.guards;
	const int total = int(t[3]) - siege_view_.u16(0x100A) - siege_view_.u16(0x1008) - siege_view_.u16(0x1006) +
		int(t[2]) + int(t[1]);
	if (total <= 0) {
		return;
	}
	const BuildingRecord* g = siege_w_.record(a.u32(0x244 + 4 * size_t(a.u8(0x6D))));
	if (!g) {
		return;  // (0x51F1F0's null: the game reads its [+0x3] anyway.)
	}
	const uint8_t town = uint8_t(siege_w_.town);
	int x = a.u16(0x5A2);
	int y = a.u16(0x5A4);
	uint8_t dir = g->type == 0x38 ? kNW : kNE;
	bool on = true;
	auto follow = [&]() {
		if (wall_way(x, y, dir)) {
		} else if (wall_way(x, y, uint8_t(dir + 0x40))) {
			dir = uint8_t(dir + 0x40);
		} else if (wall_way(x, y, uint8_t(dir - 0x40))) {
			dir = uint8_t(dir - 0x40);
		} else {
			on = false;
		}
		cell_step(x, y, dir);
	};
	static const int kClasses[4] = {8, 9, 0xA, 0xB};
	static const uint32_t kLists[4] = {0x14, 0x410, 0x80C, 0xC08};
	int n = total;
	for (int side = 0; side < 2; ++side) {
		on = true;
		for (int k = 0; k < 3; ++k) {
			follow();
		}
		const int half = n >> 1;
		for (int i = 0; i < half; ++i) {
			if (!on) {
				continue;
			}
			const int left = total - (total >> 1) * side - i;
			const int r = rand() % left;
			const int bows = int(t[1]) - siege_view_.u16(0x1006);
			int kind = 1;
			if (r >= bows) {
				const int xbows = int(t[2]) - siege_view_.u16(0x1008);
				kind = int(uint16_t(r - bows)) >= xbows ? 3 : 2;
			}
			const TownCell2 p = life_cell_pixel(x, y);
			const uint16_t id = siege_make(kClasses[kind], 0x10080u + town, p[0], p[1], kNE);
			const uint16_t cnt = siege_view_.u16(0x1004 + 2 * uint32_t(kind));
			if (cnt < 0xFF) {
				siege_view_.u32(kLists[kind] + 4 * uint32_t(cnt)) = id;
			}
			siege_view_.u16(0x1004 + 2 * uint32_t(kind)) = uint16_t(cnt + 1);
			siege_view_.u8(0x100E + uint32_t(side)) = uint8_t(siege_view_.u8(0x100E + uint32_t(side)) + 1);
			follow();
		}
		x = a.u16(0x5A6);
		y = a.u16(0x5A8);
		dir = g->type == 0x38 ? kSE : kSW;
		++n;
	}
}

// The town's soldiers on duty in peace (README «Part 9, batch 14»), in the same lists of the siege object as in a
// siege (the scene built then takes them as its own: 0x6307B0 and 0x6311E0 count those already out).
// 0x595CA0's part at 0x5960E9 (the town shown, without an army: 0x62C730 builds the scene with one): for each of the
// town's watch on duty ([0x998]) a town's point inside the walls (0x59A4F0: tag 1, free and not of grass), and there a
// swordsman of the town (class 8 numbered 0x10000 + the town: the town's look) facing north-east, kept in the siege
// object's [+0x14] list (its count [+0x1004]); then its shooters (0x59A6A0(0)).
// 0x596EE0's part at 0x597BD6 (each 1558 ms, without the army attacking, 0x633AE0): fewer swordsmen out than on duty,
// one more on a point out of sight; more, the first of the list out of sight taken away; then its shooters
// (0x59A6A0(1)).
void TownLife::town_guards(bool periodic) {
	const uint8_t town = uint8_t(siege_w_.town);
	const uint8_t duty = siege_w_.guards[0];
	auto make = [&](const TownCell2& cell) {
		const TownCell2 p = life_cell_pixel(cell[0], cell[1]);
		const uint16_t id = siege_make(8, 0x10000u + town, p[0], p[1], kNE);
		const uint16_t n = siege_view_.u16(0x1004);
		if (n < 0xFF) {
			siege_view_.u32(0x14 + 4 * uint32_t(n)) = id;
		}
		siege_view_.u16(0x1004) = uint16_t(n + 1);
	};
	if (!periodic) {
		for (int i = 0; i < int(duty); ++i) {
			TownCell2 cell;
			if (spawn_cell(true, false, true, cell)) {
				make(cell);
			}
		}
	} else {
		const uint16_t out = siege_view_.u16(0x1004);
		if (duty > out) {
			TownCell2 cell;
			if (spawn_cell(true, true, true, cell)) {
				make(cell);
			}
		} else if (duty < out) {
			for (uint16_t i = 0; i < out && i < 0xFF; ++i) {
				const Creature* c = creature(uint16_t(siege_view_.u32(0x14 + 4 * uint32_t(i))));
				if (c && !in_view_margin(c->px(), c->py())) {
					remove_creature(c->id);
					break;
				}
			}
		}
	}
	town_peace_shooters(periodic);
}

// @fn 0x59A6A0 (the town's shooters on duty in peace, [0x999..0x99B]; `periodic` from 0x596EE0): with `periodic`, of
// the first kind (bowmen, crossbowmen, musketeers) with more out than on duty, the first of its list out of sight taken
// away, and nothing else. Else, with some still to come out and pieces of the walls standing (the town's walls' list
// [0x768]: finished, past the towers (type above 0x31) and whole, [+0x2] = 0xFF less 0x5252F0's), for each kind each one
// to come out on a piece: the n-th shooter (counted along the kinds) on the piece (rand() % pieces + n · pieces) / the
// shooters to come, along the list from the first piece; with `periodic` none where it would be seen (50 pixels round
// the view), though counted; a shooter of the town (class 9, 0xA or 0xB numbered 0x10080 + the town: on the walls,
// 0x55E6E6 its first gate and a way along them) facing north-east at the piece's cell, kept in its kind's list
// ([+0x410], [+0x80C], [+0xC08], counts [+0x1006..+0x100A]) and counted at the first gate ([+0x100E]).
// Game slip: the first piece is the list's first finished one past the towers, whole or not (the count and the steps
// along the list want it whole): the shooters of the first piece may stand on a piece of the walls of the level before,
// the last whole one never had; behind fix_game_bugs() the first whole one.
void TownLife::town_peace_shooters(bool periodic) {
	static const uint32_t kLists[4] = {0x14, 0x410, 0x80C, 0xC08};
	static const int kClasses[4] = {8, 9, 0xA, 0xB};
	const std::array<uint8_t, 4>& duty = siege_w_.guards;
	if (periodic) {
		for (uint32_t k = 1; k < 4; ++k) {
			const uint16_t out = siege_view_.u16(0x1004 + 2 * k);
			if (int(duty[k]) - int(out) >= 0) {
				continue;
			}
			for (uint16_t i = 0; i < out && i < 0xFF; ++i) {
				const Creature* c = creature(uint16_t(siege_view_.u32(kLists[k] + 4 * uint32_t(i))));
				if (c && !in_view_margin(c->px(), c->py())) {
					remove_creature(c->id);
					break;
				}
			}
			return;
		}
	}
	const int total = int(duty[3]) - siege_view_.u16(0x100A) - siege_view_.u16(0x1008) - siege_view_.u16(0x1006) +
		int(duty[2]) + int(duty[1]);
	if (total <= 0) {
		return;
	}
	const uint8_t whole = uint8_t(0xFF - siege_w_.walls_level);
	auto standing = [&](const BuildingRecord* r) { return r->pending == 0 && r->type > 0x31; };
	auto counted = [&](const BuildingRecord* r) { return standing(r) && r->owner == whole; };
	uint16_t pieces = 0;
	for (uint32_t i = siege_w_.walls_head, k = 0; k < 0x10000; ++k) {
		const BuildingRecord* r = siege_w_.record(i);
		if (!r) {
			break;
		}
		pieces = uint16_t(pieces + (counted(r) ? 1 : 0));
		if (r->next >= siege_w_.record_count) {
			break;
		}
		i = r->next;
	}
	if (pieces == 0) {
		return;
	}
	const BuildingRecord* piece = siege_w_.record(siege_w_.walls_head);
	while (piece && !(fix_game_bugs() ? counted(piece) : standing(piece))) {
		piece = siege_w_.record(piece->next);
	}
	if (!piece) {
		return;  // (Not reached: the pieces counted are on the list.)
	}
	const uint8_t town = uint8_t(siege_w_.town);
	uint16_t at = 0;  // ebp: the piece's index along the counted ones.
	uint32_t n = 0;  // [esp+0x14]: the shooters, along the kinds.
	for (uint32_t k = 1; k < 4; ++k) {
		for (uint16_t made = siege_view_.u16(0x1004 + 2 * k); made < duty[k]; ++made, ++n) {
			const int r = rand() % int(pieces);
			const uint16_t pos = uint16_t((r + int(uint16_t(n)) * int(pieces)) / total);
			if (pos > at) {
				for (int steps = pos - at; steps > 0 && piece;) {
					piece = siege_w_.record(piece->next);
					if (piece && counted(piece)) {
						--steps;
					}
				}
				at = pos;
				if (!piece) {
					return;  // (The game would read past the list: not reached.)
				}
			}
			const TownCell2 p = life_cell_pixel(piece->x, piece->y);
			if (periodic && in_view_margin(p[0], p[1])) {
				continue;
			}
			const uint16_t id = siege_make(kClasses[k], 0x10080u + town, p[0], p[1], kNE);
			const uint16_t cnt = siege_view_.u16(0x1004 + 2 * k);
			if (cnt < 0xFF) {
				siege_view_.u32(kLists[k] + 4 * uint32_t(cnt)) = id;
			}
			siege_view_.u16(0x1004 + 2 * k) = uint16_t(cnt + 1);
			siege_view_.u8(0x100E) = uint8_t(siege_view_.u8(0x100E) + 1);
		}
	}
}

// @fn 0x630DC0: a soldier of the town linked into its gate's list again: from its cell (x, y) along the walls (its way
// [+0x79] with `keep`, else the first of north-west, north-east... the walls go on in; straight on, else a quarter
// turn either way; at their end back to its cell the other way, and gone when that ends too) to one of the gates'
// cells ([+0x5A2] / [+0x5A6]): that gate's, counted there ([+0x100E + g]) and put before the first in its list as far
// out or farther; its way along the walls the other way from its first step; its steps out ([+0x5A]) those walked (one
// less or more if it is on its way along them, by whether it goes out); meaning to stand 3 out (0x5614E0); its cell
// marked in the army's grid as a bowman's.
void TownLife::gate_link(Creature& c, int x0, int y0, bool keep) {
	const SiegeArmyMemory& a = army();
	uint8_t first = keep ? c.s79 : kNW;
	if (!keep) {
		// (The game turns for ever where the walls go on nowhere.)
		for (int k = 0; k < 4 && !wall_way(x0, y0, first); ++k) {
			first = uint8_t(first + 0x40);
		}
	}
	uint8_t way = first;
	// ([esp+0x13]: unset by the game when it starts on a gate's cell, whatever the stack held: not reproducible; its own
	// way kept, with or without fix_game_bugs().)
	uint8_t facing = c.s79;
	int x = x0;
	int y = y0;
	uint32_t steps = 0;
	bool second = false;
	for (int guard = 0; guard < 0x400; ++guard) {
		if ((x == a.u16(0x5A2) && y == a.u16(0x5A4)) || (x == a.u16(0x5A6) && y == a.u16(0x5A8))) {
			const uint32_t g = x == a.u16(0x5A2) && y == a.u16(0x5A4) ? 0 : 1;
			siege_view_.u8(0x100E + g) = uint8_t(siege_view_.u8(0x100E + g) + 1);
			uint16_t prev = 0;
			uint16_t at = uint16_t(siege_view_.u32(0xC + 4 * g));
			while (const Creature* o = creature(at)) {
				if (o->s5a >= uint8_t(steps)) {
					break;
				}
				prev = at;
				at = o->next_id;
			}
			c.next_id = at;
			c.gate = uint8_t(g);
			if (Creature* p = creature(prev)) {
				p->next_id = c.id;
			} else {
				siege_view_.u32(0xC + 4 * g) = c.id;
			}
			c.s79 = facing;
			if (c.s70) {
				c.s5a = uint8_t(c.target == c.s79 ? steps - 1 : steps + 1);
			} else {
				c.s5a = uint8_t(steps);
			}
			queue_place(c.id, 3);
			if (siege_attacking() && grid_cell(siege_marks_, map_, x0, y0)) {
				siege_marks_[size_t(y0) * size_t(map_.width) + size_t(x0)] |= 1;
			}
			return;
		}
		uint8_t next_way = way;
		bool go = wall_way(x, y, way);
		if (!go && wall_way(x, y, uint8_t(way - 0x40))) {
			next_way = uint8_t(way - 0x40);
			go = true;
		} else if (!go && wall_way(x, y, uint8_t(way + 0x40))) {
			next_way = uint8_t(way + 0x40);
			go = true;
		}
		if (go) {
			way = next_way;
			cell_step(x, y, way);
			++steps;
			if (steps == 1) {
				facing = uint8_t(way + 0x80);
			}
			continue;
		}
		if (second) {
			remove_creature(c.id);  // (0x6310F1: the view takes it away.)
			return;
		}
		second = true;
		way = uint8_t(first + 0x80);
		x = x0;
		y = y0;
		steps = 0;
	}
}

// @fn 0x631120: the gates' lists linked again: each gate's list taken and its count 0, then each soldier of it (in its
// order) linked from its cell along its way (0x630DC0).
void TownLife::gates_relink() {
	const SiegeArmyMemory& a = army();
	if (a.u16(0x8) == 0xFFFF) {
		return;
	}
	// (0x632780 first: the engine's [+0x5A2..], read.)
	uint16_t heads[2];
	for (uint32_t g = 0; g < 2; ++g) {
		heads[g] = uint16_t(siege_view_.u32(0xC + 4 * g));
		siege_view_.u32(0xC + 4 * g) = 0;
		siege_view_.u8(0x100E + g) = 0;
	}
	for (uint16_t head : heads) {
		uint16_t at = head;
		while (Creature* s = creature(at)) {
			const uint16_t next = s->next_id;
			gate_link(*s, s->cell_x & 0xFF, s->cell_y & 0xFF, true);
			at = next;
		}
	}
}

// 0x631A50 (0x631C93..0x6322FB, the army neither collecting nor in a retreat): the town's shooters out of the gates
// while fewer are out than the army's copies of the town's ([+0x236], [+0x23A], [+0x23E]): for each kind and gate,
// one at the gate's cell when its list is empty or its first one is past the first step (or on it but not walking).
void TownLife::gates_out() {
	const SiegeArmyMemory& a = army();
	if (a.u16(0x3C) != 0 || a.u16(0x3A) != 0) {
		return;
	}
	const uint8_t town = uint8_t(siege_w_.town);
	const TownCell2 at[2] = {life_cell_pixel(a.u16(0x5A2), a.u16(0x5A4)), life_cell_pixel(a.u16(0x5A6), a.u16(0x5A8))};
	static const int kClasses[3] = {9, 0xA, 0xB};
	static const uint32_t kLists[3] = {0x410, 0x80C, 0xC08};
	for (uint32_t k = 0; k < 3; ++k) {
		for (uint32_t g = 0; g < 2; ++g) {
			const uint16_t cnt = siege_view_.u16(0x1006 + 2 * k);
			if (cnt >= a.u16(0x236 + 4 * k)) {
				continue;
			}
			if (const Creature* h = creature(uint16_t(siege_view_.u32(0xC + 4 * g)))) {
				if (h->s5a == 0 || (h->s5a == 1 && h->seq == 2)) {
					continue;
				}
			}
			const uint16_t id = siege_make(kClasses[k], 0x10080u + town, at[g][0], at[g][1], kNE);
			if (cnt < 0xFF) {
				siege_view_.u32(kLists[k] + 4 * uint32_t(cnt)) = id;
			}
			siege_view_.u16(0x1006 + 2 * k) = uint16_t(cnt + 1);
			siege_view_.u8(0x100E + g) = uint8_t(siege_view_.u8(0x100E + g) + 1);
		}
	}
}

// @fn 0x634D80 → @fn 0x62DFB0 (the view's creature taken away, by its class's kind: 0..3 the soldiers, 4 a trebuchet, 5 the
// ram, 6 a ladder soldier, 7 the prince): a town's soldier out of its gate's list (its count down); then out of its
// kind's list, the last one put in its place, a dead one off the dead's count ([+0x22 + 2·k] the army's, [+0x2C + 2·k]
// the town's); a patrol out of its watch; a trebuchet out of theirs ([+0x578] kept on the same one; [+0x2A] the
// wrecked); the ram, the ladder soldiers, the prince forgotten. Without the army (@fn 0x634DA0), the same in the town's
// lists only.
void TownLife::siege_forget(const Creature& c) {
	if (c.mode == 20 && c.effect >= 0x28 && c.effect <= 0x2A) {
		// A pitch pot taken away (its +0x44, @fn 0x57A650): its carrier among the town's soldiers of its kind lets go
		// (@fn 0x561F50, its [+0x64] none).
		static const uint32_t kCounts[3] = {0x1006, 0x1008, 0x100A};
		static const uint32_t kLists[3] = {0x410, 0x80C, 0xC08};
		const uint32_t k = uint32_t(c.effect - 0x28);
		const uint16_t n = siege_view_.u16(kCounts[k]);
		for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
			if (Creature* o = creature(uint16_t(siege_view_.u32(kLists[k] + 4 * uint32_t(i)))); o && o->carried == c.id) {
				o->carried = 0;
				break;
			}
		}
		return;
	}
	if (c.mode == 23) {
		// @fn 0x57DA90 (a gate's +0x44, taken away): its strips off, out of the army's gates (0x630A30).
		// @fn 0x630A30: the army's gate [+0x5FC + 4·g] that is this one, none.
		for (uint32_t g = 0; g < 3; ++g) {
			if (scene_.u32(0x5FC + 4 * g) == c.id) {
				scene_.u32(0x5FC + 4 * g) = 0;
				break;
			}
		}
		return;
	}
	if (c.mode != 18 && c.mode != 19) {
		return;
	}
	const uint16_t id = c.id;
	int kind = -1;
	switch (c.cls) {
	case 8: kind = 0; break;
	case 9: kind = 1; break;
	case 0xA: kind = 2; break;
	case 0xB: kind = 3; break;
	case 0x15: kind = 4; break;
	case 0x16: kind = 5; break;
	case 0x20: kind = 6; break;
	case 0x23: kind = 7; break;
	default: return;
	}
	if (kind < 4 && c.town_side) {
		for (uint32_t g = 0; g < 2; ++g) {
			uint16_t prev = 0;
			uint16_t at = uint16_t(siege_view_.u32(0xC + 4 * g));
			while (at != 0 && at != id) {
				const Creature* o = creature(at);
				prev = at;
				at = o ? o->next_id : 0;
			}
			if (at != id) {
				continue;
			}
			if (Creature* p = creature(prev)) {
				p->next_id = c.next_id;
			} else {
				siege_view_.u32(0xC + 4 * g) = c.next_id;
			}
			siege_view_.u8(0x100E + g) = uint8_t(siege_view_.u8(0x100E + g) - 1);
			break;
		}
	}
	auto swap_out = [&](GameMemory<0x650>* m, GameMemory<0x1024>* s, uint32_t count_at, uint32_t list_at) -> bool {
		const uint16_t n = m ? m->u16(count_at) : s->u16(count_at);
		for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
			const uint32_t v = m ? m->u32(list_at + 4 * i) : s->u32(list_at + 4 * i);
			if (v != id) {
				continue;
			}
			const uint16_t last = uint16_t(n - 1);
			if (m) {
				m->u16(count_at) = last;
				m->u32(list_at + 4 * i) = m->u32(list_at + 4 * last);
				m->u32(list_at + 4 * last) = 0;
			} else {
				s->u16(count_at) = last;
				s->u32(list_at + 4 * i) = s->u32(list_at + 4 * last);
				s->u32(list_at + 4 * last) = 0;
			}
			return true;
		}
		return false;
	};
	static const uint32_t kArmyLists[4] = {0x7C, 0x11C, 0x174, 0x1BC};
	static const uint32_t kTownLists[4] = {0x14, 0x410, 0x80C, 0xC08};
	if (kind < 4) {
		if (kind == 0 && c.patrol) {
			scene_.u32(0x608 + 4 * uint32_t(c.patrol_k)) = 0;
			return;
		}
		if (swap_out(&scene_, nullptr, 0x18 + 2 * uint32_t(kind), kArmyLists[kind])) {
			if (c.dying) {
				scene_.u16(0x22 + 2 * uint32_t(kind)) = uint16_t(scene_.u16(0x22 + 2 * uint32_t(kind)) - 1);
			}
		} else if (swap_out(nullptr, &siege_view_, 0x1004 + 2 * uint32_t(kind), kTownLists[kind])) {
			if (c.dying) {
				scene_.u16(0x2C + 2 * uint32_t(kind)) = uint16_t(scene_.u16(0x2C + 2 * uint32_t(kind)) - 1);
			}
		}
		return;
	}
	switch (kind) {
	case 4: {
		const uint16_t n = scene_.u16(0x20);
		for (uint16_t i = 0; i < n && i < 8; ++i) {
			if (scene_.u32(0x1F8 + 4 * i) != id) {
				continue;
			}
			const uint16_t last = uint16_t(n - 1);
			scene_.u16(0x20) = last;
			if (scene_.u8(0x578) == last) {
				scene_.u8(0x578) = uint8_t(i);
			}
			scene_.u32(0x1F8 + 4 * i) = scene_.u32(0x1F8 + 4 * last);
			scene_.u32(0x1F8 + 4 * last) = 0;
			if (c.state != 0) {
				scene_.u16(0x2A) = uint16_t(scene_.u16(0x2A) - 1);
			}
			break;
		}
		if (c.fire != 0 && fix_game_bugs()) {
			doomed_.push_back(c.fire);  // (Its destructor, 0x564590, leaves its fire burning: put out with the fix.)
		}
		return;
	}
	case 5:
		scene_.u32(0x574) = 0;
		if (c.fire != 0 && fix_game_bugs()) {
			doomed_.push_back(c.fire);  // (Its destructor leaves its fire burning, as a trebuchet's: put out with the fix.)
		}
		return;
	case 6: scene_.u32(scene_.u32(0x210) == id ? 0x210 : 0x214) = 0; return;
	case 7: scene_.u32(0x218) = 0; return;
	default: return;
	}
}

// @fn 0x62FB90 (at a projectile's end, its aim's pixel; with the field on, [+0x77]): the view's soldiers die as the engine's
// do. For each list in turn — the town's swordsmen, bowmen, crossbowmen and musketeers (the siege object's), the army's
// (the scene's), its trebuchets — when more are shown than the engine has alive plus those already fallen ([+0x232 +
// 4·k] + [+0x2C + 2·k] the town's, [+0x21E + 4·k] + [+0x22 + 2·k] the army's), the first one of it not hit within 18
// (x + y · 17 / 11) of the pixel falls ([+0x58]; a trebuchet within 35 wrecked, [+0x2C]) and is counted; the first one
// only.
void TownLife::siege_hit(int px, int py) {
	const SiegeArmyMemory& a = army();
	if (scene_.u8(0x77) == 0) {
		return;
	}
	auto near = [&](const Creature& o, int reach) {
		return std::abs(o.px() - px) + rows_to_cols(std::abs(o.py() - py)) < reach;
	};
	static const uint32_t kTownLists[4] = {0x14, 0x410, 0x80C, 0xC08};
	for (uint32_t k = 0; k < 4; ++k) {
		const uint16_t shown = siege_view_.u16(0x1004 + 2 * k);
		if (int(a.u16(0x232 + 4 * k)) + scene_.u16(0x2C + 2 * k) >= int(shown)) {
			continue;
		}
		for (uint16_t i = 0; i < shown && i < 0xFF; ++i) {
			Creature* o = creature(uint16_t(siege_view_.u32(kTownLists[k] + 4 * uint32_t(i))));
			if (o && near(*o, 0x12) && !o->dying) {
				o->dying = true;
				scene_.u16(0x2C + 2 * k) = uint16_t(scene_.u16(0x2C + 2 * k) + 1);
				return;
			}
		}
	}
	static const uint32_t kArmyLists[4] = {0x7C, 0x11C, 0x174, 0x1BC};
	for (uint32_t k = 0; k < 4; ++k) {
		const uint16_t shown = scene_.u16(0x18 + 2 * k);
		if (int(a.u16(0x21E + 4 * k)) + scene_.u16(0x22 + 2 * k) >= int(shown)) {
			continue;
		}
		for (uint16_t i = 0; i < shown; ++i) {
			Creature* o = creature(uint16_t(scene_.u32(kArmyLists[k] + 4 * uint32_t(i))));
			if (o && near(*o, 0x12) && !o->dying) {
				o->dying = true;
				scene_.u16(0x22 + 2 * k) = uint16_t(scene_.u16(0x22 + 2 * k) + 1);
				return;
			}
		}
	}
	const uint16_t shown = scene_.u16(0x20);
	if (int(a.u16(0x22E)) + scene_.u16(0x2A) >= int(shown)) {
		return;
	}
	for (uint16_t i = 0; i < shown && i < 8; ++i) {
		Creature* t = creature(uint16_t(scene_.u32(0x1F8 + 4 * uint32_t(i))));
		if (t && near(*t, 0x23) && t->state == 0) {
			t->state = 1;
			scene_.u16(0x2A) = uint16_t(scene_.u16(0x2A) + 1);
			return;
		}
	}
}

// @fn 0x577CB0 (the swordsman's animation's end, before 0x55FFC0's): its blow (0xF) kills its foe ([+0x74]) when more of its
// kind are shown than the engine has alive plus those fallen: an army's swordsman at a town's soldier (its [+0x78] the
// kind + 0x80, the bit then taken off; the town's lists), a town's one at the ram (5: while the army's ammunition [+0x4] is
// 1, the ram wrecked; the game zeroes the army's [+0x4] too, the engine's: given back, take_siege_writes) or at
// the army's soldiers or a trebuchet (4); the foe falls ([+0x58]; a trebuchet wrecked) and is counted.
void TownLife::sword_strike(Creature& c) {
	if (c.seq != 0x0F || !siege_w_.present) {
		return;
	}
	const SiegeArmyMemory& a = army();
	uint8_t code = c.aim_code;
	if (code & 0x80) {
		code &= 0x7F;
		c.aim_code = code;
		static const uint32_t kTownLists[4] = {0x14, 0x410, 0x80C, 0xC08};
		if (code > 4) {
			return;
		}
		const uint32_t k = code;
		const uint16_t shown = k < 4 ? siege_view_.u16(0x1004 + 2 * k) : 0;
		if (int(a.u16(0x232 + 4 * k)) + scene_.u16(0x2C + 2 * k) >= int(shown) || k == 4) {
			return;
		}
		for (uint16_t i = 0; i < shown && i < 0xFF; ++i) {
			if (siege_view_.u32(kTownLists[k] + 4 * uint32_t(i)) != c.aim_target) {
				continue;
			}
			if (Creature* o = creature(c.aim_target); o && !o->dying) {
				o->dying = true;
				scene_.u16(0x2C + 2 * k) = uint16_t(scene_.u16(0x2C + 2 * k) + 1);
			}
			return;
		}
		return;
	}
	if (code == 5) {
		if (a.u32(0x4) == 1 && scene_.u32(0x574) == c.aim_target) {
			if (Creature* ram = creature(c.aim_target); ram && ram->state == 0) {
				ram->state = 1;
				siege_w_.army.u32(0x4) = 0;  // 0x577E77, given back to the engine (take_siege_writes).
				siege_writes_.ammo_zeroed = true;
			}
		}
		return;
	}
	if (code > 4) {
		return;
	}
	static const uint32_t kArmyLists[5] = {0x7C, 0x11C, 0x174, 0x1BC, 0x1F8};
	const uint32_t k = code;
	const uint16_t shown = scene_.u16(0x18 + 2 * k);
	if (int(a.u16(0x21E + 4 * k)) + scene_.u16(0x22 + 2 * k) >= int(shown)) {
		return;
	}
	for (uint16_t i = 0; i < shown; ++i) {
		if (scene_.u32(kArmyLists[k] + 4 * uint32_t(i)) != c.aim_target) {
			continue;
		}
		Creature* o = creature(c.aim_target);
		if (!o || (k == 4 ? o->state != 0 : o->dying)) {
			return;
		}
		if (k == 4) {
			o->state = 1;
		} else {
			o->dying = true;
		}
		scene_.u16(0x22 + 2 * k) = uint16_t(scene_.u16(0x22 + 2 * k) + 1);
		return;
	}
}

// @fn 0x631A50: each frame, for the army of the town shown: the scene built when it attacks and isn't (taken away and
// built again when 0x100 ticks old); its trebuchets made one a frame at the road's start up to its [+0x22E] (the
// army's arriving or attacking, [+0x20] below it, the start's cell not marked: 0x631B00..); the town's shooters out of
// the gates (0x631C93..); the target's smoke and fire.
void TownLife::siege_frame(const SiegeWorld& w) {
	if (!w.present) {
		if (scene_.u8(0x7A) != 0) {
			siege_take_away(true);
		}
		siege_w_ = w;
		walls_grid_ok_ = false;
		// 0x5960E9: a town just shown without an army, its soldiers on duty.
		if (guards_due_) {
			guards_due_ = false;
			town_guards(false);
		}
		return;
	}
	siege_w_ = w;
	walls_grid_ok_ = false;
	guards_due_ = false;  // (With an army the scene is built instead, 0x596112.)
	const SiegeArmyMemory& a = army();
	if (w.tick - scene_.u32(0x618) > 0x100 && scene_.u8(0x7A) != 0) {
		siege_take_away(true);
		scene_.u32(0x618) = w.tick;
	}
	if (scene_.u8(0x7A) == 0) {
		if (!siege_attacking()) {
			return;
		}
		siege_build();
	}
	// The trebuchets (0x631AE1): while the ram is there and fewer than the army's [+0x22E], one a frame at the road's
	// start, but not while a soldier stands on the start's cell or its next two to the south.
	if (scene_.u32(0x574) != 0 && scene_.u16(0x20) < a.u16(0x22E)) {
		int x0 = scene_.u16(0x36);
		int y0 = scene_.u16(0x38) + 2;
		bool make = true;
		for (int i = 0; i < 4 && make; ++i) {
			int x = x0;
			int y = y0;
			for (int j = 0; j < 4 && make; ++j) {
				if (map_.in(x, y) && siege_attacking() && !siege_marks_.empty() &&
					siege_marks_[size_t(y) * size_t(map_.width) + size_t(x)] >= 1) {
					make = false;
				}
				cell_step(x, y, 0xE0);
			}
			cell_step(x0, y0, kNE);
		}
		if (make && scene_.u16(0x20) < 8) {
			const uint16_t id = siege_make(0x15, (uint32_t(scene_.u8(0x76)) << 8) + uint32_t(w.town), 0, 0, kNE);
			scene_.u32(0x1F8 + 4 * size_t(scene_.u16(0x20))) = id;
			if (Creature* t = creature(id)) {
				t->until = scene_.u32(0x58C);
			}
			scene_.u16(0x20) = uint16_t(scene_.u16(0x20) + 1);
		}
	}
	gates_out();
	siege_target_fire();
}

// 0x6322FB.. (0x631A50's end, each frame): the target's smoke and fire, at its record's cell's middle (the target
// [+0x6C] of [+0x250], below the targets' count [+0x242]; no targets' list: its fire forgotten, not put out). Below 2/3
// of its life ([+0x240]) a puff of smoke (0x400024: 64 pixels up) every 200 + 1200 · life / 0x10000 ms of the view's
// clock ([+0x620], [+0x624] the last), its grey 25 + 345 · life / 0x10000, with the port's wind; about its middle 10
// pixels to either side and 6.5 up or down meant, but rand() % 0x140000 and % 0xCF0F0 of 16.16 pixels from a rand() of
// 15 bits: every puff from about 10 to the left and 6.5 up (a game slip; behind fix_game_bugs() spread as meant, by a
// rand() of 30 bits). Below 1/3 its fire (0x4000B0 + its size 3 − 9 · life / 0x10000 << 8, [+0x628]) at its middle,
// made again when its size changes; above, the fire put out.
void TownLife::siege_target_fire() {
	const SiegeArmyMemory& a = army();
	if (a.u32(0x250) == 0) {
		scene_.u32(0x628) = 0;
		return;
	}
	const uint8_t k = a.u8(0x6C);
	if (k >= a.u16(0x242) || k >= siege_w_.targets.size()) {
		return;
	}
	const SiegeWorld::Target& t = siege_w_.targets[k];
	const TownCell2 p = life_cell_pixel(t.x, t.y);
	const uint32_t life = a.u16(0x240);
	if (life * 3 < 0x20000) {
		const uint32_t wait = ((life * 1200) >> 16) + 200;
		if (now_ > scene_.u32(0x620)) {
			scene_.u32(0x624) = scene_.u32(0x620);
			auto spread = [&](uint32_t range) {
				if (!fix_game_bugs()) {
					return uint32_t(rand()) % range;
				}
				const uint32_t hi = uint32_t(rand());
				return ((hi << 15) | uint32_t(rand())) % range;
			};
			const uint32_t ry = spread(0xCF0F0);
			const uint32_t rx = spread(0x140000);
			const int32_t y16 = int32_t((uint32_t(p[1]) << 16) + ry - 0x67878u);
			const int32_t x16 = int32_t((uint32_t(p[0] - 10) << 16) + rx);
			const uint16_t id = siege_effect(0x400024, x16, y16, kNE);
			scene_.u32(0x620) = now_ + wait;
			if (Creature* e = creature(id)) {
				const int32_t w = wind_strength_;
				e->alpha = uint8_t(((life * 345) >> 16) + 0x19);
				e->move_x = (battle_math::sine(wind_dir_) * w + 500) / 1000;
				e->move_y = (500 - battle_math::cosine(wind_dir_) * w) / 1000;
			}
		} else if (now_ + wait < scene_.u32(0x620)) {
			scene_.u32(0x620) = now_ + wait;
		}
	}
	if (life * 3 < 0x10000) {
		const uint8_t level = uint8_t(3 - ((life * 9) >> 16));
		if (scene_.u32(0x628) != 0) {
			Creature* e = creature(uint16_t(scene_.u32(0x628)));
			if (e && e->look && e->look->variant == level) {
				if (effect_moved(*e, p[0], p[1], 0)) {
					place(*e);
				}
			} else {
				remove_creature(uint16_t(scene_.u32(0x628)));
				scene_.u32(0x628) = 0;
			}
		}
		if (scene_.u32(0x628) == 0) {
			scene_.u32(0x628) = siege_effect(0x4000B0 + (uint32_t(level) << 8), p[0] << 16, p[1] << 16, kNE);
		}
	} else if (scene_.u32(0x628) != 0) {
		remove_creature(uint16_t(scene_.u32(0x628)));
		scene_.u32(0x628) = 0;
	}
}

// A point of the army's tick where the game runs its view's scene (with the scene built; under [+0x77] but 0x62974E
// and 0x6297BE; 0x628242, the scene's tick, at the tick's start whatever the army does). Done: the marches (0x62B860 → the field's target, its seeds, the tents: 0x6284E5, 0x6287A4, 0x62888A,
// 0x62898E, 0x628D10, 0x6293D7, 0x6294EB, 0x629534, 0x62996D, 0x629A95, 0x629B0A, 0x629BF4) and the target fallen
// (0x62974E: its fire taken away), the trebuchet nearest the gate and the towers' fire (0x6283BF), the town's swordsmen
// out of the gate when the army is beaten (0x628D35), the soldiers back while the ransom is paid (0x628AAF), the siege
// engines' [+0x2E] capped (0x6297BE), the retreat's point once all are off the map (0x629B43).
void TownLife::siege_point(uint32_t at, const SiegeWorld& w) {
	if (at == 0x628242 && w.present) {
		// 0x628242 (each tick the view shows the town, out of a battle, whatever the army does): the scene's tick on,
		// catching up a tick more when behind (0x631A80 builds it again when 0x100 behind).
		uint32_t& age = scene_.u32(0x618);
		++age;
		if (age < w.tick) {
			++age;
		}
		return;
	}
	if (!w.present || scene_.u8(0x7A) == 0) {
		return;
	}
	siege_w_.army = w.army;
	siege_w_.tick = w.tick;
	siege_w_.ransom_tick = w.ransom_tick;
	const SiegeArmyMemory& a = army();
	auto seed_at = [&](uint16_t x, uint16_t y) {
		if (!map_.in(x, y)) {
			return;
		}
		const uint16_t tx = scene_.u16(0x10);
		const uint16_t ty = scene_.u16(0x12);
		scene_.u16(0x10) = x;
		scene_.u16(0x12) = y;
		flow_seed(false);
		scene_.u16(0x10) = tx;
		scene_.u16(0x12) = ty;
	};
	if (at == 0x6283BF && scene_.u8(0x77) != 0) {
		// 0x6283BF: the trebuchet nearest the gate ([+0x578]: of the standing ones, the view's distance with y · 17 /
		// 11 from the gate's cell's middle), then without a ransom or retreat the towers fire (0x62E970).
		const uint16_t n = scene_.u16(0x20);
		const uint8_t cur = scene_.u8(0x578);
		const Creature* curc = cur < n ? creature(uint16_t(scene_.u32(0x1F8 + 4 * size_t(cur)))) : nullptr;
		if (n != 0 && (cur >= n || (curc && curc->state != 0))) {
			int64_t best = 0x7FFFFFFF;
			const TownCell2 g = life_cell_pixel(w.army.u16(0x8), w.army.u16(0xA));
			for (uint16_t k = 0; k < n; ++k) {
				const Creature* t = creature(uint16_t(scene_.u32(0x1F8 + 4 * size_t(k))));
				if (!t || t->state != 0) {
					continue;
				}
				const int32_t ex = t->px() - g[0];
				const int32_t ey = rows_to_cols(t->py() - g[1]);
				const int64_t d = int64_t(ey) * ey + int64_t(ex) * ex;
				if (d <= best) {
					best = d;
					scene_.u8(0x578) = uint8_t(k);
				}
			}
		}
		if (w.army.u16(0x3C) == 0 && w.army.u16(0x3A) == 0) {
			siege_w_.targets = w.targets;
			towers_fire();
		}
	}
	if (at == 0x62974E) {
		if (scene_.u32(0x628) != 0) {
			remove_creature(uint16_t(scene_.u32(0x628)));
		}
		scene_.u32(0x620) = 0xFFFFFFFF;
		scene_.u32(0x624) = 0;
		scene_.u32(0x628) = 0;
		return;
	}
	if (at == 0x6297BE) {
		// 0x6297BE (whatever the field): the trebuchet nearest the gate's [+0x2E] no more than the army's [+0x22C] (its
		// trebuchets' troops' low word), the ram's no more than its ammunition ([+0x4]).
		const uint8_t k = scene_.u8(0x578);
		if (k < scene_.u16(0x20)) {
			if (Creature* t = creature(uint16_t(scene_.u32(0x1F8 + 4 * uint32_t(k))))) {
				if (a.u16(0x22C) < t->ammo) {
					t->ammo = a.u16(0x22C);
				}
			}
		}
		if (Creature* r = creature(uint16_t(scene_.u32(0x574)))) {
			if (a.u32(0x4) < r->ammo) {
				r->ammo = uint16_t(a.u32(0x4));
			}
		}
		return;
	}
	if (scene_.u8(0x77) == 0) {
		return;
	}
	switch (at) {
	case 0x6284E5: {
		// The march as it arrives (0x6284E5..0x628724): at the middle of the road's time nothing but the tents; at the
		// camp's time ([+0x42] = [+0x44]) to the next group's building, or without groups to the gate's flank (with its
		// seeds), then the tents shown.
		const uint32_t mid = (uint32_t(a.u16(0x66)) + a.u16(0x44)) >> 1;
		if (a.u16(0x42) != mid) {
			if (a.u16(0x8) != 0xFFFF && a.u16(0x42) == a.u16(0x44)) {
				if (a.u8(0x6F) == 0xFF) {
					flow_target(a.u16(0x5CA), a.u16(0x5CE), false);
					seed_at(a.u16(0x5CC), a.u16(0x5D0));
				} else {
					const BuildingRecord* r = siege_w_.record(a.u32(0x258 + 8 * size_t(a.u8(0x6F))));
					if (r) {
						flow_target(r->x, r->y, true);
					}
				}
				seed_at(a.u16(0xC), a.u16(0xE));
			} else if (a.u16(0x42) == 0) {
				if (a.u16(0x8) != 0xFFFF) {
					flow_target(a.u16(0x5CA), a.u16(0x5CE), false);
					seed_at(a.u16(0x5CC), a.u16(0x5D0));
					seed_at(a.u16(0xC), a.u16(0xE));
				}
			} else {
				return;
			}
		}
		siege_tents(true);
		return;
	}
	case 0x6287A4:
		flow_target(a.u16(0x5CA), a.u16(0x5CE), false);
		seed_at(a.u16(0x5CC), a.u16(0x5D0));
		seed_at(a.u16(0xC), a.u16(0xE));
		siege_tents(true);
		return;
	case 0x62888A: {
		const BuildingRecord* r = siege_w_.record(a.u32(0x258 + 8 * size_t(a.u8(0x6F))));
		if (r) {
			flow_target(r->x, r->y, true);
		}
		seed_at(a.u16(0xC), a.u16(0xE));
		siege_tents(true);
		return;
	}
	case 0x62898E:
		flow_target(scene_.u16(0x36), scene_.u16(0x38), false);
		siege_tents(true);
		return;
	case 0x628D10:
		flow_target(scene_.u16(0x3E), scene_.u16(0x40), false);
		siege_tents(false);
		return;
	case 0x6293D7:
	case 0x6294EB:
	case 0x629534:
	case 0x629B0A:
		flow_target(a.u16(0x8), a.u16(0xA), false);
		siege_tents(true);
		return;
	case 0x62996D:
	case 0x629BF4:
		flow_target(scene_.u16(0x3E), scene_.u16(0x40), false);
		siege_tents(true);
		return;
	case 0x629A95:
		flow_target(scene_.u16(0x36), scene_.u16(0x38), false);
		siege_tents(true);
		return;
	case 0x629B43: {
		// In a retreat with the field still to the road's start: once none of the army is left on the map (each kind's
		// and the trebuchets' shown less fallen) and no ram stands, the field to the retreat's point, the tents away.
		if (a.u16(0x3A) == 0 || scene_.u16(0x10) != scene_.u16(0x36) || scene_.u16(0x12) != scene_.u16(0x38)) {
			return;
		}
		bool none = true;
		for (uint32_t k = 0; k < 5; ++k) {
			if (int(scene_.u16(0x18 + 2 * k)) - int(scene_.u16(0x22 + 2 * k)) > 0) {
				none = false;
			}
		}
		if (const Creature* r = creature(uint16_t(scene_.u32(0x574))); r && r->state == 0) {
			return;
		}
		if (!none) {
			return;
		}
		flow_target(scene_.u16(0x3E), scene_.u16(0x40), false);
		siege_tents(false);
		return;
	}
	case 0x628AAF: {
		// The ransom's second half: the army's soldiers back at the retreat's point, one a second of the view's clock
		// ([+0x588], kept within a second of it), but not while one of the army is on that cell: its swordsmen with
		// their sacks (0x20000 + the town) up to its troops, then its bowmen, its crossbowmen, its musketeers.
		const int rx = int16_t(scene_.u16(0x3E));
		const int ry = int16_t(scene_.u16(0x40));
		if (siege_attacking() && grid_cell(siege_marks_, map_, rx, ry) &&
			siege_marks_[size_t(ry) * size_t(map_.width) + size_t(rx)] >= 1) {
			return;
		}
		uint32_t& due = scene_.u32(0x588);
		if (due > now_) {
			if (due > now_ + 1000) {
				due = now_ + 1000;
			}
			return;
		}
		due = now_ + 1000;
		const TownCell2 p = life_cell_pixel(rx, ry);
		const uint32_t town = uint8_t(w.town);
		static const uint32_t kCounts[4] = {0x21E, 0x222, 0x226, 0x22A};
		static const uint32_t kLists[4] = {0x7C, 0x11C, 0x174, 0x1BC};
		static const int kClasses[4] = {8, 9, 0xA, 0xB};
		for (uint32_t k = 0; k < 4; ++k) {
			const uint16_t n = scene_.u16(0x18 + 2 * k);
			if (n >= a.u16(kCounts[k])) {
				continue;
			}
			const uint16_t id = siege_make(kClasses[k], k == 0 ? 0x20000u + town : town, p[0], p[1], kNE);
			if (kLists[k] + 4 * uint32_t(n) < (k == 3 ? 0x1F8u : kLists[k + 1])) {
				scene_.u32(kLists[k] + 4 * uint32_t(n)) = id;
			}
			scene_.u16(0x18 + 2 * k) = uint16_t(n + 1);
			break;
		}
		return;
	}
	case 0x628D35: {
		// The army beaten, neither retreating nor collecting, at a gate: a swordsman of the town out at the gate's cell
		// each tick while fewer are out than its watch ([+0x232]), but not while one of the army is on that cell.
		if (a.u8(0x78) == 0 || a.u16(0x3A) != 0 || a.u16(0x3C) != 0 || a.u16(0x8) == 0xFFFF) {
			return;
		}
		const int gx = int16_t(a.u16(0x8));
		const int gy = int16_t(a.u16(0xA));
		if (siege_attacking() && grid_cell(siege_marks_, map_, gx, gy) &&
			siege_marks_[size_t(gy) * size_t(map_.width) + size_t(gx)] >= 1) {
			return;
		}
		const uint16_t n = siege_view_.u16(0x1004);
		if (n >= a.u16(0x232)) {
			return;
		}
		const TownCell2 p = life_cell_pixel(gx, gy);
		const uint16_t id = siege_make(8, 0x10000u + uint32_t(uint8_t(w.town)), p[0], p[1], kNE);
		if (n < 0xFF) {
			siege_view_.u32(0x14 + 4 * size_t(n)) = id;
		}
		siege_view_.u16(0x1004) = uint16_t(n + 1);
		return;
	}
	default:
		return;
	}
}

namespace {

int seq_index(const LcrAnim& a, int id) {
	for (size_t i = 0; i < a.sequences.size(); ++i) {
		if (a.sequences[i].id == (id & 0x1F)) {
			return int(i);
		}
	}
	return -1;
}

// @fn 0x55A1C0: a direction turned one of the look's steps (256 / its directions) towards `to`, the shorter way.
void turn_towards(uint8_t& dir, uint8_t to, size_t directions) {
	const uint8_t step_size = uint8_t(0x100 / std::max<size_t>(1, directions));
	const uint8_t ccw = uint8_t(dir - to);
	const uint8_t cw = uint8_t(to - dir);
	if (ccw > cw) {
		dir = dir == kNW ? 0 : uint8_t(dir + step_size);
	} else {
		dir = dir == 0 ? kNW : uint8_t(dir - step_size);
	}
}

}  // namespace

// @fn 0x560750: a step begun to the middle of the cell (x, y): its way ([+0x3C]: a diagonal, straight or none by the
// signs of the pixels' differences beyond 3), its time (240 000, or 340 000 within 3 pixels, / the look's speed), its
// motion a ms, its cell ([+0x6C], [+0x6E]).
void TownLife::soldier_begin(Creature& c, int x, int y) {
	const TownCell2 p = life_cell_pixel(x, y);
	const int dx = p[0] - c.px();
	const int dy = p[1] - c.py();
	if (dx > 3) {
		c.target = dy > 3 ? 0x60 : dy < -3 ? 0x20 : 0x40;
	} else if (dx < -3) {
		c.target = dy > 3 ? 0xA0 : dy < -3 ? 0xE0 : 0xC0;
	} else {
		c.target = dy > 0 ? 0x80 : 0x00;
	}
	const uint32_t base = std::abs(dx) <= 3 && std::abs(dy) <= 3 ? 0x53020u : 0x3AB20u;
	const uint32_t speed = c.look && c.look->speed ? c.look->speed : 160;
	const int32_t total = int32_t(base / speed);
	c.done = 0;
	c.total = uint16_t(total);
	c.step_x = total ? int32_t(dx << 16) / total : 0;
	c.step_y = total ? int32_t(dy << 16) / total : 0;
	c.cell_x = uint16_t(x);
	c.cell_y = uint16_t(y);
}

// @fn 0x55FFF0: a step down the army's field from the cell (x, y): its distance there (0xFFFF none: no step); within the
// ram's reach of the gate ([+0x80] + 1 cells) on a path a soldier of the army attacking counts it 2 farther, and the
// path's cells around too (the beaten army's soldiers between its reach and 10 more the same); of the five ways ahead
// to either side (its facing, then 0x20 more each side up to 0x80, the left one first) the cell nearest down the field
// at the `near` or farther (one within the reach on a path only for the beaten army or a town's soldier: 0x630760)
// that it may take (+0x5C: 0x560850, its grid's byte below `f6`; with `f6` 0 or 1 no blocking creature there), farther
// than `lag` or as far but nearer than here; a town's soldier while the ransom is paid inside the town keeps inside.
// Nearer than here, or as near, at most a quarter turn and 2 more than `near`: that cell marked and the step begun.
bool TownLife::soldier_downhill(Creature& c, int x, int y, uint16_t near, uint8_t mark, uint8_t f6, uint16_t lag) {
	const SiegeArmyMemory& a = army();
	if (!siege_w_.present) {
		return false;
	}
	uint32_t d = siege_distance(x, y);
	if (d == 0xFFFF) {
		return false;
	}
	auto on_path = [&](int cx, int cy) { return !map_.in(cx, cy) || map_.ground_at(cx, cy) == kPathClass; };
	auto gate_distance = [&](int cx, int cy) {
		return uint32_t(cell_distance(int(int16_t(a.u16(0x8))), int(int16_t(a.u16(0xA))), cx, cy)) & 0xFFFF;
	};
	bool path_cost = false;
	const uint32_t r = gate_distance(x, y);
	if (r <= uint32_t(c.near) + 1 && on_path(x, y) && a.u8(0x78) == 0 && c.look_kind == 0) {
		d += 2;
		path_cost = true;
	} else if (a.u8(0x78) != 0 && !(c.look_kind & 1)) {
		if (r < uint32_t(c.near) + 0xA && r > c.near) {
			if (on_path(x, y)) {
				d += 2;
			}
			path_cost = true;
		}
	}
	const bool keep_inside = a.u8(0x79) != 0 && (c.look_kind & 1) && map_.inside(x, y);
	uint32_t best = keep_inside ? 0 : 0xFFFF;
	uint8_t best_dir = c.dir;
	int best_x = x;
	int best_y = y;
	auto consider = [&](uint8_t dir, bool right) {
		int nx = x;
		int ny = y;
		cell_step(nx, ny, dir);
		uint32_t v = siege_distance(nx, ny);
		if (path_cost && on_path(nx, ny)) {
			v = (v + 1) & 0xFFFF;
		}
		if (a.u8(0x79) != 0 && (c.look_kind & 1) && map_.inside(x, y)) {
			if ((v & 0xFFFF) > (best & 0xFFFF) && map_.inside(nx, ny) && soldier_may_enter(c, nx, ny, f6)) {
				best = v;
				best_x = nx;
				best_y = ny;
				best_dir = dir;
			}
			return;
		}
		if ((v & 0xFFFF) >= (best & 0xFFFF) || (v & 0xFFFF) < near) {
			return;
		}
		const uint32_t r2 = gate_distance(nx, ny);
		const bool reach_ok = right ? r2 >= c.near : r2 > c.near;
		if (!(reach_ok || !on_path(nx, ny) || a.u8(0x78) != 0 || c.look_kind == 1)) {
			return;
		}
		if (!soldier_may_enter(c, nx, ny, f6)) {
			return;
		}
		if ((v & 0xFFFF) > lag || ((v & 0xFFFF) == lag && (v & 0xFFFF) < (d & 0xFFFF))) {
			best = v;
			best_x = nx;
			best_y = ny;
			best_dir = dir;
		}
	};
	for (uint32_t k = 0; k <= 0x80; k += 0x20) {
		consider(uint8_t(c.dir - k), false);
		consider(uint8_t(c.dir + k), true);
	}
	uint8_t turn = uint8_t(best_dir - c.dir);
	if (turn > 0x80) {
		turn = uint8_t(-turn);
	}
	uint32_t here = d & 0xFFFF;
	uint32_t there = best & 0xFFFF;
	bool go = false;
	if (keep_inside) {
		// (0x5606CB: the comparison the other way round inside the town while the ransom is paid.)
		const uint32_t e = there < 0x7FFF ? there : 0;
		go = here < e || (here == e && turn <= 0x40 && int32_t(e) >= int32_t(near) + 2);
	} else {
		go = there < here || (there == here && turn <= 0x40 && int32_t(here) >= int32_t(near) + 2);
	}
	if (!go) {
		return false;
	}
	c.target = best_dir;
	if (siege_attacking() && grid_cell(siege_marks_, map_, best_x, best_y)) {
		siege_marks_[size_t(best_y) * size_t(map_.width) + size_t(best_x)] |= mark;
	}
	c.s70 = true;
	soldier_begin(c, best_x, best_y);
	return true;
}

// @fn 0x560850 (the soldiers' +0x5C): a cell it may step to: the army's grid's byte there below `f6` (0x630C40), and with
// `f6` 0 or 1 no creature on it but the siege's (classes 8..0xB, 0x12, 0x15..0x17, 0x20, 0x23, 0x24: the table
// 0x56094C).
bool TownLife::soldier_may_enter(const Creature& c, int x, int y, uint8_t f6) {
	if (siege_attacking() && grid_cell(siege_marks_, map_, x, y) &&
		siege_marks_[size_t(y) * size_t(map_.width) + size_t(x)] >= f6) {
		return false;
	}
	if (f6 > 1 || !map_.in(x, y)) {
		return true;
	}
	for (const Creature& o : creatures_) {
		if (o.id == c.id) {
			continue;
		}
		const bool siege = (o.cls >= 8 && o.cls <= 0xB) || o.cls == 0x12 || (o.cls >= 0x15 && o.cls <= 0x17) ||
			o.cls == 0x20 || o.cls == 0x23 || o.cls == 0x24;
		if (siege) {
			continue;
		}
		for (const TownCell2& cell : o.cells) {
			if (cell[0] == x && cell[1] == y) {
				return false;
			}
		}
	}
	return true;
}


// @fn 0x561520 (the bowmen's, crossbowmen's and musketeers' +0x58, `close` 0x55E8C0's: at its `near` or within `lag` as a
// ladder soldier): what a shooter does at its cell. None in a retreat (nor a town's one while the ransom is paid).
// An army's shooter (none while it collects) aims at (the view's distance: x² + (y · 17 / 11)²): with groups to come
// and `close`, the group's building (22 pixels up); else the nearest of the town's bowmen, crossbowmen and musketeers
// out; beaten, of its swordsmen; else the target tower ([+0x250]'s [+0x6C]) or, not beaten, the gate (at their top: 17
// pixels in from the side it faces, or 22 up). A town's shooter aims at the nearest of the army's bowmen, crossbowmen
// and musketeers, else of its swordsmen, else at its trebuchet nearest the gate while it stands (its top). Too far
// (0x12D9E) without `close`: nothing; it faces its aim (by the creature's pixel but for an army's at a building; a
// quarter's way within 22.5°, the diagonals between) and, farther than 0x1DE84 while the army arrives, only that (3);
// else its aim kept ([+0x74] the creature, [+0x78] its kind, + 0x80 for the army's, [+0x7C], [+0x7E] the point) and 4
// within 0x16412, 1 farther (one on the walls always 1).
uint8_t TownLife::shooter_choice(Creature& c, bool close) {
	const SiegeArmyMemory& a = army();
	if (!siege_w_.present || a.u16(0x3A) > 0) {
		return 0;
	}
	if (a.u8(0x79) != 0 && (c.look_kind & 1)) {
		return 0;
	}
	int64_t best = 0x7FFFFFFF;
	uint8_t code = 0;
	int32_t dx = 0;
	int32_t dyc = 0;
	uint16_t aimed = 0;  // [esp+0x20]: the creature aimed at (itself for a building or the gate)
	auto aim_at_top = [&](int px, int py, uint16_t who) -> bool {
		dx = px - c.px();
		int32_t dy = py - c.py();
		if (std::abs(dy) < std::abs(dx)) {
			if (dx < 0) {
				dx += 0x11;
				dy -= 0x11;
			} else {
				if (dx > 0) {
					dx -= 0x11;
				}
				dy -= 0x11;
			}
		} else if (dy > 0xB) {
			dy -= 0x16;
		}
		dyc = rows_to_cols(dy);
		const int64_t d = int64_t(dyc) * dyc + int64_t(dx) * dx;
		if (d >= 0x7FFFFFFF) {
			return false;
		}
		best = d;
		c.aim_x = int16_t(c.px() + dx);
		c.aim_y = int16_t(c.py() + cols_to_rows(dyc));
		aimed = who;
		code = 4;
		return true;
	};
	// The nearest of a list of soldiers not hit (their pixel kept as the aim), `k` its code.
	auto nearest = [&](bool town_list, uint32_t count_at, uint32_t list_at, uint8_t k) {
		const uint16_t n = town_list ? siege_view_.u16(count_at) : scene_.u16(count_at);
		for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
			const uint32_t v = town_list ? siege_view_.u32(list_at + 4 * uint32_t(i)) : scene_.u32(list_at + 4 * uint32_t(i));
			const Creature* o = creature(uint16_t(v));
			if (!o || o->dying) {
				continue;
			}
			const int32_t ox = o->px() - c.px();
			const int32_t oy = rows_to_cols(o->py() - c.py());
			const int64_t d = int64_t(oy) * oy + int64_t(ox) * ox;
			if (d < best) {
				best = d;
				c.aim_x = int16_t(o->px());
				c.aim_y = int16_t(o->py());
				aimed = o->id;
				code = k;
			}
		}
	};
	if (c.look_kind & 1) {
		// 0x561AD5: a town's shooter aims at the nearest of the army's bowmen, crossbowmen and musketeers, else of its
		// swordsmen, else at its trebuchet nearest the gate ([+0x578], standing: its top).
		nearest(false, 0x1A, 0x11C, 1);
		nearest(false, 0x1C, 0x174, 2);
		nearest(false, 0x1E, 0x1BC, 3);
		if (best == 0x7FFFFFFF) {
			nearest(false, 0x18, 0x7C, 0);
		}
		if (best == 0x7FFFFFFF) {
			const uint8_t k = scene_.u8(0x578);
			if (k >= scene_.u16(0x20)) {
				return 0;
			}
			const Creature* t = creature(uint16_t(scene_.u32(0x1F8 + 4 * uint32_t(k))));
			if (!t || t->state != 0 || !aim_at_top(t->px(), t->py(), t->id)) {
				return 0;
			}
		}
	} else if (a.u16(0x3C) != 0) {
		return 0;
	} else if (a.u8(0x6F) != 0xFF && close) {
		const BuildingRecord* r = siege_w_.record(a.u32(0x258 + 8 * size_t(a.u8(0x6F))));
		if (!r) {
			return 0;
		}
		const TownCell2 p = life_cell_pixel(r->x, r->y);
		const int py = p[1] - 0x16;
		dx = p[0] - c.px();
		dyc = rows_to_cols(py - c.py());
		const int64_t d = int64_t(dyc) * dyc + int64_t(dx) * dx;
		if (d >= 0x7FFFFFFF) {
			return 0;
		}
		best = d;
		aimed = c.id;
		c.aim_x = int16_t(p[0]);
		c.aim_y = int16_t(py);
		code = 4;
	} else {
		// 0x561677: the nearest of the town's bowmen, crossbowmen and musketeers out; beaten, of its swordsmen.
		nearest(true, 0x1006, 0x410, 1);
		nearest(true, 0x1008, 0x80C, 2);
		nearest(true, 0x100A, 0xC08, 3);
		if (best == 0x7FFFFFFF && a.u8(0x78) != 0) {
			nearest(true, 0x1004, 0x14, 0);
		}
		if (best == 0x7FFFFFFF) {
			bool found = false;
			if (a.u16(0x242) > 0 && a.u32(0x250) != 0) {
				// The target's record: the engine's [+0x250] list isn't in the army's memory; its cell comes in the world.
				if (siege_w_.target_x >= 0) {
					const TownCell2 p = life_cell_pixel(siege_w_.target_x, siege_w_.target_y);
					found = aim_at_top(p[0], p[1], c.id);
				}
			}
			if (!found) {
				if (a.u8(0x78) != 0) {
					return 0;
				}
				const TownCell2 p = life_cell_pixel(a.u16(0x8), a.u16(0xA));
				if (!aim_at_top(p[0], p[1], c.id)) {
					return 0;
				}
			}
		}
	}
	if (best > 0x12D9E && !close) {
		return 0;
	}
	if (code != 4 || (c.look_kind & 1)) {
		// 0x561D9B: its way to the creature aimed at, from their pixels.
		if (const Creature* o = creature(aimed)) {
			dx = o->px() - c.px();
			dyc = rows_to_cols(o->py() - c.py());
		}
	}
	const int32_t ax = std::abs(dx);
	const int32_t ay = std::abs(dyc);
	uint8_t dir;
	if (414 * ax > 1000 * ay) {
		dir = dx > 0 ? 0x40 : 0xC0;
	} else if (414 * ay > 1000 * ax) {
		dir = dyc > 0 ? 0x80 : 0x00;
	} else if (dyc > 0) {
		dir = dx > 0 ? 0x60 : 0xA0;
	} else {
		dir = dx > 0 ? 0x20 : 0xE0;
	}
	c.target = dir;
	if (best > 0x1DE84 && a.u16(0x42) != 0) {
		return 3;
	}
	c.aim_target = aimed;
	c.aim_code = (c.look_kind & 1) ? code : uint8_t(code + 0x80);
	return best < 0x16412 && !c.town_side ? 4 : 1;
}

// @fn 0x577FB0 (the swordsman's +0x58): what a swordsman does at its cell. Nothing unless its army is through the walls
// ([+0x78]) or has groups to come; an army's one nothing in a retreat nor while the ransom is paid. A town's one goes
// for the nearest of the army's swordsmen not hit, else of its bowmen, crossbowmen and musketeers, else its trebuchet
// nearest the gate ([+0x578]) standing, else its ram standing (by their middle 11 pixels up, 17 in from the side it
// faces or 11 nearer); an army's one, with groups to come, the nearest cell of the group's building's footprint
// (17 and 11 pixels a cell along its class's rows and columns, 0x672F84), else the nearest of the town's swordsmen,
// else of its shooters, else the target tower's top. Farther than 0x70E40 (0x1210 with groups) nothing. It faces its
// foe (by its pixel; an army's at a building or the tower by that point): a town's one while the ransom is paid backs
// off inside the town (its way's back, then 0x20 on, then 0x40 the other way: a cell inside, no swordsman of the
// army's grid there, that it may step to and the field reaches: 2, the step begun); within 0x484 it strikes (1: its
// foe [+0x74], [+0x78] its kind, + 0x80 for the army's; with groups the dust of its blow at the building, an effect
// 0x20 8 high a cell its way; its sound 0xEE8E the sound's); else, outside the town only, a step its way, or 0x20 to
// its right, or to its left, likewise (2).
uint8_t TownLife::sword_choice(Creature& c) {
	const SiegeArmyMemory& a = army();
	if (!siege_w_.present || (a.u8(0x78) == 0 && a.u8(0x6F) == 0xFF)) {
		return 0;
	}
	const bool town_side = (c.look_kind & 1) != 0;
	if (a.u16(0x3A) > 0 && !town_side) {
		return 0;
	}
	int64_t best = 0x7FFFFFFF;
	uint8_t code = 0;
	uint16_t aimed = 0;
	int32_t dx = 0;
	int32_t dyc = 0;
	auto nearest = [&](bool town_list, uint32_t count_at, uint32_t list_at, uint8_t k) {
		const uint16_t n = town_list ? siege_view_.u16(count_at) : scene_.u16(count_at);
		for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
			const uint32_t v = town_list ? siege_view_.u32(list_at + 4 * uint32_t(i)) : scene_.u32(list_at + 4 * uint32_t(i));
			const Creature* o = creature(uint16_t(v));
			if (!o || o->dying) {
				continue;
			}
			const int32_t ox = o->px() - c.px();
			const int32_t oy = rows_to_cols(o->py() - c.py());
			const int64_t d = int64_t(oy) * oy + int64_t(ox) * ox;
			if (d < best) {
				best = d;
				aimed = o->id;
				code = k;
			}
		}
	};
	auto engine_at = [&](const Creature& t, uint8_t k) {
		int32_t ex = t.px() - c.px();
		int32_t ey = t.py() - c.py() - 0xB;
		if (std::abs(ex) > std::abs(ey)) {
			if (ex < 0) {
				ex += 0x11;
			} else if (ex > 0) {
				ex -= 0x11;
			}
		} else {
			ey = ey > 0 ? ey - 0xB : ey + 0xB;
		}
		const int32_t eyc = rows_to_cols(ey);
		const int64_t d = int64_t(eyc) * eyc + int64_t(ex) * ex;
		if (d >= 0x7FFFFFFF) {
			return false;
		}
		best = d;
		aimed = t.id;
		code = k;
		dx = ex;
		dyc = eyc;
		return true;
	};
	if (town_side) {
		nearest(false, 0x18, 0x7C, 0);
		if (best == 0x7FFFFFFF) {
			nearest(false, 0x1A, 0x11C, 1);
			nearest(false, 0x1C, 0x174, 2);
			nearest(false, 0x1E, 0x1BC, 3);
		}
		if (best == 0x7FFFFFFF) {
			bool found = false;
			const uint8_t k = scene_.u8(0x578);
			if (k < scene_.u16(0x20)) {
				const Creature* t = creature(uint16_t(scene_.u32(0x1F8 + 4 * uint32_t(k))));
				found = t && t->state == 0 && engine_at(*t, 4);
			}
			if (!found) {
				const Creature* r = creature(uint16_t(scene_.u32(0x574)));
				if (!r || r->state != 0 || !engine_at(*r, 5)) {
					return 0;
				}
			}
		}
	} else {
		if (a.u16(0x3A) != 0 || a.u16(0x3C) != 0) {
			return 0;
		}
		if (a.u8(0x6F) != 0xFF) {
			const BuildingRecord* r = siege_w_.record(a.u32(0x258 + 8 * size_t(a.u8(0x6F))));
			if (!r) {
				return 0;  // (0x51F1F0's null: the game reads it anyway.)
			}
			const TownCell2 p = life_cell_pixel(r->x, r->y);
			const int cls = r->type < 0x39 ? kBuildClass[r->type] : 0;
			const int rows = kClassRows[cls & 0xF];
			const int cols = kClassCols[cls & 0xF];
			if (rows <= 0) {
				return 0;
			}
			for (int i = 0, ox = 0, oy = 0; i < rows; ++i, ox -= 0x11, oy -= 0xB) {
				int32_t ex = ox - c.px() + p[0];
				int32_t ey = oy - c.py() + p[1];
				for (int j = 0; j < cols; ++j, ex += 0x11, ey -= 0xB) {
					const int32_t eyc = rows_to_cols(ey);
					const int64_t d = int64_t(ex) * ex + int64_t(eyc) * eyc;
					if (d < best) {
						best = d;
						aimed = c.id;
						code = 4;
						dx = ex;
						dyc = eyc;
					}
				}
			}
		} else {
			nearest(true, 0x1004, 0x14, 0);
			if (best == 0x7FFFFFFF) {
				nearest(true, 0x1006, 0x410, 1);
				nearest(true, 0x1008, 0x80C, 2);
				nearest(true, 0x100A, 0xC08, 3);
			}
			if (best == 0x7FFFFFFF) {
				if (a.u16(0x242) == 0 || siege_w_.target_x < 0) {
					return 0;
				}
				const TownCell2 p = life_cell_pixel(siege_w_.target_x, siege_w_.target_y);
				dx = p[0] - c.px();
				int32_t dy = p[1] - c.py();
				if (std::abs(dy) < std::abs(dx)) {
					if (dx < 0) {
						dx += 0x11;
					} else if (dx > 0) {
						dx -= 0x11;
					}
					dy -= 0x11;
				} else if (dy > 0xB) {
					dy -= 0x16;
				}
				dyc = rows_to_cols(dy);
				const int64_t d = int64_t(dyc) * dyc + int64_t(dx) * dx;
				if (d >= 0x7FFFFFFF) {
					return 0;
				}
				best = d;
				aimed = c.id;
				code = 4;
			}
		}
	}
	if (best > 0x70E40 || (a.u8(0x6F) != 0xFF && best > 0x1210)) {
		return 0;
	}
	if (code < 4 || town_side) {
		if (const Creature* o = creature(aimed)) {
			dx = o->px() - c.px();
			dyc = rows_to_cols17(o->py() - c.py());
		}
	}
	const int32_t ax = std::abs(dx);
	const int32_t ay = std::abs(dyc);
	uint8_t dir;
	if (414 * ax > 1000 * ay) {
		dir = dx > 0 ? 0x40 : 0xC0;
	} else if (414 * ay > 1000 * ax) {
		dir = dyc > 0 ? 0x80 : 0x00;
	} else if (dyc > 0) {
		dir = dx > 0 ? 0x60 : 0xA0;
	} else {
		dir = dx > 0 ? 0x20 : 0xE0;
	}
	const TownCell2 cell = life_pixel_cell(c.px(), c.py());
	auto taken = [&](int x, int y) {
		return siege_attacking() && grid_cell(siege_marks_, map_, x, y) &&
			siege_marks_[size_t(y) * size_t(map_.width) + size_t(x)] >= 2;  // 0x630C40 (…, 2)
	};
	auto step_to = [&](uint8_t way, bool inside) -> bool {
		int nx = cell[0];
		int ny = cell[1];
		cell_step(nx, ny, way);
		if ((inside && !map_.inside(nx, ny)) || taken(nx, ny) || !soldier_can_step(c, cell[0], cell[1], way) ||
			siege_distance(nx, ny) >= 0x7FFF) {
			return false;
		}
		c.target = way;
		if (siege_attacking() && grid_cell(siege_marks_, map_, nx, ny)) {
			siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] |= 2;  // 0x630CC0
		}
		soldier_begin(c, nx, ny);
		const TownCell2 now = life_pixel_cell(c.px(), c.py());
		if (siege_attacking() && grid_cell(siege_marks_, map_, now[0], now[1])) {
			siege_marks_[size_t(now[1]) * size_t(map_.width) + size_t(now[0])] &= uint8_t(~2u);  // 0x630D40
		}
		return true;
	};
	if (a.u8(0x79) != 0 && town_side) {
		if (!map_.inside(cell[0], cell[1])) {
			return 0;
		}
		uint8_t way = uint8_t(dir + 0x80);
		for (int k = 0; k < 3; ++k) {
			if (step_to(way, true)) {
				return 2;
			}
			way = uint8_t(way + (k == 0 ? 0x20 : 0xC0));
		}
		return 0;
	}
	if (best <= 0x484) {
		c.aim_target = aimed;
		c.aim_code = town_side ? code : uint8_t(code + 0x80);
		c.target = dir;
		sound(0xEE8E, c.px(), c.py());  // 0x578C1F: its blow's.
		if (a.u8(0x6F) != 0xFF) {
			static const int kDust[8][2] = {{0, -0x16}, {0x11, -0xB}, {0x22, 0}, {0x11, 0xB}, {0, 0x16}, {-0x11, 0xB},
				{-0x22, 0}, {-0x11, -0xB}};
			const int* o = kDust[dir >> 5];
			siege_effect(0x80020, (c.px() + o[0]) << 16, (c.py() + o[1]) << 16, kNE);
		}
		return 1;
	}
	if (map_.inside(cell[0], cell[1])) {
		return 0;
	}
	uint8_t way = dir;
	for (int k = 0; k < 3; ++k) {
		if (step_to(way, false)) {
			return 2;
		}
		way = uint8_t(way + (k == 0 ? 0x20 : 0xC0));
	}
	return 0;
}

// @fn 0x571ED0: a defender at the top of a ladder soldier's ladder: its army not through the walls, and the first of the
// gate's list on its side (the siege object's [+0x10 − 4·k], k its flank) standing at the gate's cell, not hit.
bool TownLife::ladder_defended(const Creature& c) {
	if (!siege_w_.present || army().u8(0x78) != 0) {
		return false;
	}
	const uint32_t k = (c.number >> 7) & 1;
	const Creature* d = creature(uint16_t(siege_view_.u32(0x10 - 4 * k)));
	return d && !d->dying && d->s5a == 0;
}

// @fn 0x571DA0: a ladder soldier with a defender at its ladder's top (0x571ED0's test) calls up the nearest of the army's
// swordsmen not hit and not called yet ([+0x8C] none; 17 · dy for the rows): its [+0x88] that one, that one's [+0x8C]
// it.
void TownLife::ladder_call(Creature& c) {
	if (!ladder_defended(c)) {
		return;
	}
	int64_t best = 0x7FFFFFFF;
	uint16_t pick = 0;
	const uint16_t n = scene_.u16(0x18);
	for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
		const Creature* s = creature(uint16_t(scene_.u32(0x7C + 4 * uint32_t(i))));
		if (!s || s->dying || s->foe != 0) {
			continue;
		}
		const int32_t ex = c.px() - s->px();
		const int32_t ey = rows_to_cols17(c.py() - s->py());
		const int64_t d = int64_t(ey) * ey + int64_t(ex) * ex;
		if (d < best) {
			best = d;
			pick = s->id;
		}
	}
	if (Creature* s = creature(pick)) {
		c.climber = s->id;
		s->foe = c.id;
	}
}

// @fn 0x579380 (the swordsman's way to the ladder it was called up, its [+0x8C]): its place's offset back to 0 a pixel a
// time; given up (both forgotten) once no defender is at that gate, in a retreat or while the ransom is paid, or once
// through the walls. Within 10 pixels (straight, no 17 / 11) it climbs: the ladder soldier calls the next one and
// shows it going up (0x95; the swordsman hidden and still while each is the other's foe). Within 0x70E40 it has the
// field go to that flank (seeded inside the gate, the tents) and steps towards the ladder (a quarter's way within 15°,
// north or south within 32.6°, else a diagonal; or 0x20 to either side) to a cell none of the army's grid has, it may
// take and the field reaches (2); within 0x484 with no step it waits facing it (3).
uint8_t TownLife::sword_to_ladder(Creature& c) {
	if (c.dying) {
		return 0;
	}
	c.off_x = int16_t(c.off_x > 0 ? c.off_x - 1 : c.off_x < 0 ? c.off_x + 1 : 0);
	c.off_y = int16_t(c.off_y > 0 ? c.off_y - 1 : c.off_y < 0 ? c.off_y + 1 : 0);
	if (!siege_w_.present) {
		return 0;
	}
	const SiegeArmyMemory& a = army();
	Creature* l = creature(c.foe);
	const uint32_t k = l ? (l->number >> 7) & 1 : 0;
	if (!l || siege_view_.u32(0x10 - 4 * k) == 0 || a.u16(0x3A) != 0 || a.u16(0x3C) != 0 || a.u8(0x78) != 0) {
		if (l) {
			l->climber = 0;
		}
		c.foe = 0;
		return 0;
	}
	const int32_t dx = l->px() - c.px();
	const int32_t dy = l->py() - c.py();
	const int64_t d = int64_t(dx) * dx + int64_t(dy) * dy;
	if (d <= 0x64) {
		l->climber = 0;
		ladder_call(*l);
		l->foe = c.id;
		l->frame = anim_start(*l, 0x95);
		place(*l);
		return 2;
	}
	if (d > 0x70E40) {
		return 0;
	}
	if (scene_.u16(0x10) != a.u16(0x5CA + 2 * k) || scene_.u16(0x12) != a.u16(0x5CE + 2 * k)) {
		flow_target(a.u16(0x5CA + 2 * k), a.u16(0x5CE + 2 * k), false);
		if (map_.in(a.u16(0xC), a.u16(0xE))) {
			const uint16_t tx = scene_.u16(0x10);
			const uint16_t ty = scene_.u16(0x12);
			scene_.u16(0x10) = a.u16(0xC);
			scene_.u16(0x12) = a.u16(0xE);
			flow_seed(false);  // 0x62B960
			scene_.u16(0x10) = tx;
			scene_.u16(0x12) = ty;
		}
		siege_tents(true);
	}
	const int32_t ax = std::abs(dx);
	const int32_t ay = std::abs(dy);
	uint8_t dir;
	if (268 * ax > 1000 * ay) {
		dir = dx > 0 ? 0x40 : 0xC0;
	} else if (640 * ay > 1000 * ax) {
		dir = dy > 0 ? 0x80 : 0x00;
	} else if (dy > 0) {
		dir = dx > 0 ? 0x60 : 0xA0;
	} else {
		dir = dx > 0 ? 0x20 : 0xE0;
	}
	const TownCell2 cell = life_pixel_cell(c.px(), c.py());
	auto step_to = [&](uint8_t way) -> bool {
		int nx = cell[0];
		int ny = cell[1];
		cell_step(nx, ny, way);
		if ((siege_attacking() && grid_cell(siege_marks_, map_, nx, ny) &&
				siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] >= 1) ||
			!soldier_can_step(c, cell[0], cell[1], way) || siege_distance(nx, ny) >= 0x7FFF) {
			return false;
		}
		c.target = way;
		if (siege_attacking() && grid_cell(siege_marks_, map_, nx, ny)) {
			siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] |= 2;
		}
		if (siege_attacking() && grid_cell(siege_marks_, map_, cell[0], cell[1])) {
			siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] &= uint8_t(~2u);
		}
		soldier_begin(c, nx, ny);
		return true;
	};
	if (step_to(dir)) {
		return 2;
	}
	if (d <= 0x484) {
		return 3;
	}
	if (step_to(uint8_t(dir + 0x20)) || step_to(uint8_t(dir - 0x20))) {
		return 2;
	}
	return 0;
}

// @fn 0x561F60 (a defender's pitch reaching the ladder, at its pot's frame 20): the climber on the ladder it aims at
// ([+0x74]: the ladder soldier with a climber, not falling) falls (its [+0x58]: the ladder soldier's 0x91 shows the
// climber falling) when more of the army's swordsmen are shown than the engine has alive plus those fallen, counted.
void TownLife::pitch_hit(const Creature& carrier) {
	if (!siege_w_.present) {
		return;
	}
	Creature* l = creature(carrier.aim_target);
	if (!l || l->foe == 0 || l->dying) {
		return;
	}
	if (int(army().u16(0x21E)) + scene_.u16(0x22) < int(scene_.u16(0x18))) {
		l->dying = true;
		scene_.u16(0x22) = uint16_t(scene_.u16(0x22) + 1);
	}
}

// @fn 0x560970 (an army's soldier; `near_shot` 0x561520's 4): it stands ([+0x3A] 1) and aims: walking or standing (2, 5,
// 0xB2, 0xCC) it raises its weapon (0xC once, 0x8C); aiming (0xB, 0xD, 0xF, 0x13, 0x14, 0xAC, 0xCE) it shoots: near,
// 0xE once if its look has it (0x8E), else after 0xF its 0x14 if it has it, else 0xF; reloading (0x10, 0xAE) 0x10.
// A soldier on the walls at its gate's cell, the first of its list, with pitch in the town's store and the ladder of
// the other flank (the scene's [+0x214] for the first gate, [+0x210] for the second) with a climber: it aims at that
// ladder soldier and instead of its weapon pours pitch: walking or standing it takes up the pot (an effect 0x28, 0x29
// or 0x2A by its kind, 13 pixels lower and drawn 70 up, facing the ladder; carried, [+0x64]: raised, 0x8C, then
// pouring, 0xF) and stands (0xCC); aiming, 0xEC; reloading, 0xEE.
uint8_t TownLife::shooter_aim(Creature& c, bool near_shot) {
	c.done = 0;
	c.total = 1;
	const auto has = [&](int id) { return seq_index(*c.look, id) >= 0; };
	bool pitch = false;
	if (c.town_side && siege_w_.pitch != 0 && c.s5a == 0) {
		const uint32_t ladders[2] = {0x214, 0x210};
		for (uint32_t g = 0; g < 2; ++g) {
			if (siege_view_.u32(0xC + 4 * g) != c.id) {
				continue;
			}
			if (const Creature* l = creature(uint16_t(scene_.u32(ladders[g]))); l && l->foe != 0) {
				c.aim_target = l->id;
				pitch = true;
			}
		}
	}
	switch (c.seq) {
	case 0x02: case 0x05: case 0xB2: case 0xCC:
		if (pitch) {
			const Creature* l = creature(c.aim_target);
			const uint32_t pot = c.cls == 9 ? 0x28 : c.cls == 0xA ? 0x29 : 0x2A;
			const uint16_t id = siege_effect(0x460000 + pot, c.x, c.y + 0xD0000, uint8_t((l ? l->dir : 0) + 0x80));
			if (Creature* e = creature(id)) {
				e->frame = anim_start(*e, 0x8C);  // @fn 0x57B110: an effect's sequence set.
				place(*e);
				e->next_seq = 0x0F;
			}
			c.carried = id;
			return anim_start(c, 0xCC);
		}
		return anim_start(c, 0x8C);
	case 0x0B: case 0x0D: case 0x0F: case 0x13: case 0x14: case 0xAC: case 0xCE:
		if (pitch) {
			return anim_start(c, 0xEC);
		}
		if (near_shot && has(0x0E)) {
			return anim_start(c, 0x8E);
		}
		if (c.seq == 0x0F && has(0x14)) {
			return anim_start(c, 0x14);
		}
		return anim_start(c, 0x0F);
	case 0x10: case 0xAE:
		return anim_start(c, pitch ? 0xEE : 0x10);
	default:
		return c.frame;
	}
}

// @fn 0x561330: a soldier may step from (x, y) in `dir`: the cell there on the map, no object but a node or a spawner, or
// a gate's piece on a street; its ground a street, its edge or grass, or a path: not within the ram's reach of the gate
// ([+0x80]) for an army's soldier while it attacks (a beaten army's ones not from within 10 more of it to within it).
bool TownLife::soldier_can_step(const Creature& c, int x, int y, uint8_t dir) {
	const SiegeArmyMemory& a = army();
	int nx = x;
	int ny = y;
	cell_step(nx, ny, dir);
	if (!map_.in(nx, ny)) {
		return false;
	}
	const uint8_t ground = map_.ground_at(nx, ny);
	const int object = map_.object_at(nx, ny);
	if (object >= 0) {
		if (object == kGateClass) {
			return ground == 0x18 || ground == 0x10 || ground == 0x17;
		}
		if (object != 0x30 && object != 0x31) {
			return false;
		}
	}
	if (ground == 0x10 || ground == 0x17 || ground == 0x28) {
		return true;
	}
	if (ground != kPathClass) {
		return false;
	}
	auto gate_distance = [&](int cx, int cy) {
		return uint32_t(cell_distance(int(int16_t(a.u16(0x8))), int(int16_t(a.u16(0xA))), cx, cy)) & 0xFFFF;
	};
	if (gate_distance(nx, ny) <= c.near) {
		if (a.u8(0x78) == 0) {
			if (a.u16(0x3A) == 0 && !(c.look_kind & 1)) {
				return false;
			}
			return true;
		}
	} else if (a.u8(0x78) == 0) {
		return true;
	}
	if (c.look_kind & 1) {
		return true;
	}
	const uint32_t r = gate_distance(x, y);
	if (r >= uint32_t(c.near) + 0xA) {
		return true;
	}
	return !(gate_distance(x, y) > c.near);
}

// @fn 0x5719A0 (the ladder soldier's +0x58; nothing when `close`): with the army attacking, not beaten and no groups to
// come, within 10 and 0x70E40 pixels² of its flank ([+0x5CA + 2·k], k its number's 0x80), it has the army's field go
// to that flank (0x62B860, a seed at the gate's cell 0x62B960, the tents: 0x62DD70); it faces the flank (a quarter's
// way within 15°, the north or south within 32.6°, else a diagonal) and steps that way, or 0x20 to its right (beyond
// 34 pixels), or 0x20 to its left, to a cell no soldier of the army has, it may step to (0x561330) and no farther down
// the field: that cell marked and the step begun (2).
uint8_t TownLife::ladder_choice(Creature& c, bool close) {
	const SiegeArmyMemory& a = army();
	if (close || !siege_w_.present || a.u8(0x78) != 0 || a.u8(0x6F) != 0xFF) {
		return 0;
	}
	const uint32_t k = (c.number >> 7) & 1;
	const int fx = a.u16(0x5CA + 2 * k);
	const int fy = a.u16(0x5CE + 2 * k);
	const TownCell2 p = life_cell_pixel(fx, fy);
	const int32_t dx = p[0] - c.px();
	const int32_t dy = p[1] - c.py();
	const int32_t d2 = dy * dy + dx * dx;
	if (d2 <= 0x64 || d2 > 0x70E40) {
		return 0;
	}
	if (scene_.u16(0x10) != fx || scene_.u16(0x12) != fy) {
		flow_target(fx, fy, false);
		const uint16_t tx = scene_.u16(0x10);
		const uint16_t ty = scene_.u16(0x12);
		if (map_.in(a.u16(0xC), a.u16(0xE))) {
			scene_.u16(0x10) = a.u16(0xC);
			scene_.u16(0x12) = a.u16(0xE);
			flow_seed(false);
			scene_.u16(0x10) = tx;
			scene_.u16(0x12) = ty;
		}
		siege_tents(true);
	}
	const int32_t ax = std::abs(dx);
	const int32_t ay = std::abs(dy);
	uint8_t dir;
	if (268 * ax > 1000 * ay) {
		dir = dx > 0 ? 0x40 : 0xC0;
	} else if (640 * ay > 1000 * ax) {
		dir = dy > 0 ? 0x80 : 0x00;
	} else if (dy > 0) {
		dir = dx > 0 ? 0x60 : 0xA0;
	} else {
		dir = dx > 0 ? 0x20 : 0xE0;
	}
	const TownCell2 cell = life_pixel_cell(c.px(), c.py());
	const uint16_t here = siege_distance(cell[0], cell[1]);
	auto try_dir = [&](uint8_t way) -> bool {
		int nx = cell[0];
		int ny = cell[1];
		cell_step(nx, ny, way);
		if (siege_attacking() && grid_cell(siege_marks_, map_, nx, ny) &&
			siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] >= 1) {
			return false;
		}
		if (!soldier_can_step(c, cell[0], cell[1], way)) {
			return false;
		}
		if (siege_distance(nx, ny) > here) {
			return false;
		}
		c.target = way;
		if (siege_attacking() && grid_cell(siege_marks_, map_, nx, ny)) {
			siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] |= 1;
		}
		soldier_begin(c, nx, ny);
		if (siege_attacking() && grid_cell(siege_marks_, map_, cell[0], cell[1])) {
			siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] &= uint8_t(~1u);
		}
		return true;
	};
	if (try_dir(dir)) {
		return 2;
	}
	if (d2 <= 0x484) {
		return 0;
	}
	if (try_dir(uint8_t(dir + 0x20))) {
		return 2;
	}
	if (try_dir(uint8_t(dir - 0x20))) {
		return 2;
	}
	return 0;
}

// At a soldier's sequence's end (its look's animation's +0x8): @fn 0x55FFC0 for every one: but walking (2, 0xB, 0x13)
// its step done (so it decides again at once), raising its weapon (0x8C) a step of 1 to do. The ladder soldier's first
// (@fn 0x571350; with the town's soldiers on the walls, more: to come): standing (5) at its flank, it turns to the army's
// way there ([+0x5D2]) and then raises its ladder (0x16 once, 0x96), the army's field going to the other flank; up the
// ladder (0x18, after 0x96 its grid's byte taken) it stays while the army attacks, gives up while it collects (0xF6,
// then stands), and in a retreat leaves its ladder (an effect 0x81 fading after a minute) and turns about (0x97, then
// 0xD); then busy ([+0x3A] 1) unless what comes is 2, 5, 0xB or 0xD.
void TownLife::soldier_sequence_end(Creature& c) {
	const SiegeArmyMemory& a = army();
	if (c.cls == 8) {
		sword_strike(c);  // (0x577CB0, then 0x55FFC0's below.)
	}
	if (c.cls == 0x20) {
		const bool attacking = siege_w_.present && a.u8(0x78) == 0;
		const uint32_t k = (c.number >> 7) & 1;
		// (0x571496: through the walls or the army gone: giving up while the ransom is paid, staying while it attacks,
		// else leaving its ladder, an effect 0x81 fading after a minute, and turning about.)
		auto leave = [&] {
			if (siege_w_.present && a.u8(0x79) != 0) {
				c.next_seq = 0xF6;
			} else if (siege_w_.present && a.u16(0x3A) == 0) {
				c.next_seq = 0x18;
			} else {
				const uint16_t id = siege_effect(0x81, c.x, c.y, c.dir);
				siege_fade(id, 0xEA60, -0x80);
				c.next_seq = 0x97;
			}
		};
		auto up_the_ladder = [&] {
			if (attacking) {
				if (c.climber == 0) {
					ladder_call(c);  // 0x571DA0
				}
				c.next_seq = 0x18;
			} else {
				leave();
			}
		};
		// The defender at its ladder's top (the first of the other gate's list) and its kind.
		Creature* top = creature(uint16_t(siege_view_.u32(0x10 - 4 * k)));
		switch (c.seq) {
		case 0x0F:
			// Its climber's blow at the defender at the gate's cell: it falls when more of its kind are shown than the
			// engine has alive plus those fallen.
			if (top && top->s5a == 0 && !top->dying) {
				const uint32_t kind = top->cls == 9 ? 1 : top->cls == 0xA ? 2 : top->cls == 0xB ? 3 : 0;
				const int shown = int(siege_view_.u16(0x1004 + 2 * kind)) - int(scene_.u16(0x2C + 2 * kind));
				if (int(a.u16(0x232 + 4 * kind)) < shown) {
					top->dying = true;
					scene_.u16(0x2C + 2 * kind) = uint16_t(scene_.u16(0x2C + 2 * kind) + 1);
				}
			}
			[[fallthrough]];
		case 0x19:
		case 0x95:
			// Up there (0x95 its climber gone up, 0x19 standing): another blow while a defender stands at the gate's
			// cell, waiting while one is in that list, else the climber coming down (0xF5).
			if (!attacking) {
				c.next_seq = 0xF5;
			} else if (top && !top->dying && top->s5a == 0) {
				c.next_seq = 0x0F;
			} else {
				c.next_seq = top ? 0x19 : 0xF5;
			}
			break;
		case 0x91:
			// Its climber hit (its [+0x58], 0x561F60): the climber dead at once (lying, 0xB1, gone at its next step) and
			// the fallen body left at the ladder's foot (an effect 0x82 fading at 63 a second); itself whole again, up
			// its ladder.
			if (Creature* f = creature(c.foe)) {
				f->dying = true;
				f->dead_time = 1;
				f->dir = kSW;
				f->frame = anim_start(*f, 0xB1);
				place(*f);
			}
			{
				const uint16_t id = siege_effect(0x82, c.x, c.y, c.dir);
				siege_fade(id, 0, -0x3F);
			}
			c.foe = 0;
			c.dying = false;
			c.next_seq = 0x18;
			break;
		case 0xF5:
			// Its climber come down: walking again from the ladder's foot, each forgetting the other.
			if (Creature* f = creature(c.foe)) {
				f->dir = c.dir;
				f->frame = anim_start(*f, 2);
				place(*f);
				f->foe = 0;
			}
			c.foe = 0;
			if (attacking) {
				c.next_seq = 0x18;
			} else {
				leave();
			}
			break;
		default: break;
		}
		switch (c.seq) {
		case 0x05: {
			if (!attacking) {
				break;
			}
			const TownCell2 cell = life_pixel_cell(c.px(), c.py());
			if (cell[0] != a.u16(0x5CA + 2 * k) || cell[1] != a.u16(0x5CE + 2 * k)) {
				break;
			}
			c.target = a.u8(0x5D2);
			if (c.dir != c.target) {
				c.next_seq = 5;
				break;
			}
			c.next_seq = 0x96;
			flow_target(a.u16(0x5CC - 2 * k), a.u16(0x5D0 - 2 * k), false);
			const uint16_t tx = scene_.u16(0x10);
			const uint16_t ty = scene_.u16(0x12);
			if (map_.in(a.u16(0xC), a.u16(0xE))) {
				scene_.u16(0x10) = a.u16(0xC);
				scene_.u16(0x12) = a.u16(0xE);
				flow_seed(false);
				scene_.u16(0x10) = tx;
				scene_.u16(0x12) = ty;
			}
			siege_tents(true);
			break;
		}
		case 0x96: {
			// Its cell's byte taken (0x571474: the 1 of one that walked there, 0x5719A0).
			const TownCell2 cell = life_pixel_cell(c.px(), c.py());
			if (siege_attacking() && grid_cell(siege_marks_, map_, cell[0], cell[1])) {
				siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] &= uint8_t(~1u);
			}
			up_the_ladder();
			break;
		}
		case 0x18:
			up_the_ladder();
			break;
		case 0x97:
			c.dir = uint8_t(c.dir + 0x80);
			c.next_seq = 0x0D;
			break;
		case 0xF6:
			c.foe = 0;
			c.next_seq = 5;
			break;
		default: break;
		}
	}
	if (c.seq != 2 && c.seq != 0x13 && c.seq != 0x0B) {
		c.done = 0;
		c.total = 0;
	}
	if (c.seq == 0x8C) {
		c.done = 0;
		c.total = 1;
	}
	if (c.cls == 0x20) {
		const uint8_t n = c.next_seq;
		const bool keep = n == 2 || n == 5 || n == 0x0B || n == 0x0D;
		if (!keep) {
			c.done = 0;
			c.total = 1;
		}
	}
}

// 0x590610 for a projectile (class 0x17) → @fn 0x576990: from the pixel (x16, y16) to the middle of the cell (the
// number's high bytes), its heights from and to (its second and low bytes), its kind `type` (0 an arrow, 1 a bolt, 2 a
// ball, 3 a cannonball, 4 a burning arrow, 5 a burning bolt: a look of the class of that first parameter, the first or
// one at random); its way's length (√(x² + (y · 17 / 11)²), at least 1), its arc's height (its look's second
// parameter + rand() % its third, · √length / 32), its way (8, by 5 · |y| against 12 · |x|).
uint16_t TownLife::projectile_make(int32_t x16, int32_t y16, uint32_t number, uint8_t type) {
	const std::vector<const LcrAnim*>& looks = people[0x17];
	const LcrAnim* look = nullptr;
	uint32_t n = 0;
	for (const LcrAnim* l : looks) {
		if (!l || l->params.empty() || l->params[0] != type) {
			continue;
		}
		++n;
		if (n == 1 || uint32_t(rand()) % n == 0) {
			look = l;
		}
	}
	if (!look || look->directions.empty()) {
		return 0;
	}
	Creature c;
	c.cls = 0x17;
	c.mode = 21;
	c.look = look;
	c.id = new_id();
	c.number = number;
	c.x = x16;
	c.y = y16;
	c.from_x = int16_t(x16 >> 16);
	c.from_y = int16_t(y16 >> 16);
	const TownCell2 to = life_cell_pixel(int(number >> 24), int((number >> 16) & 0xFF));
	c.aim_x = int16_t(to[0]);
	c.aim_y = int16_t(to[1]);
	const int32_t dx = to[0] - c.from_x;
	const int32_t dyc = rows_to_cols(to[1] - c.from_y);
	int32_t length = int32_t(std::sqrt(double(int64_t(dyc) * dyc + int64_t(dx) * dx)));
	if ((length & 0xFFFF) == 0) {
		length = 1;
	}
	c.way_length = uint16_t(length);
	c.way_done = 0;
	c.height_from = uint8_t(number >> 8);
	c.height_to = uint8_t(number);
	const uint32_t base = look->params.size() > 1 ? look->params[1] : 0;
	const uint32_t range = look->params.size() > 2 && look->params[2] ? look->params[2] : 1;
	uint8_t arc = uint8_t(uint32_t(rand()) % range + base);
	arc = uint8_t((int32_t(std::sqrt(double(c.way_length))) * arc) >> 5);
	c.arc = arc;
	c.frame = anim_start(c, 0);
	const int32_t ay = std::abs(dyc);
	const int32_t ax = std::abs(dx);
	if (5 * ay > 12 * ax) {
		c.dir = dyc > 0 ? 0x80 : 0x00;
	} else if (5 * ax > 12 * ay) {
		c.dir = dx > 0 ? 0x40 : 0xC0;
	} else if (dyc > 0) {
		c.dir = dx > 0 ? 0x60 : 0xA0;
	} else {
		c.dir = dx > 0 ? 0x20 : 0xE0;
	}
	c.rise = c.height_from;
	place(c);
	made_.push_back(std::move(c));
	return made_.back().id;
}

// @fn 0x576E80: a projectile's flight: on by the frame's ms · its look's speed / 10 000 pixels (16.16; not past its
// way's end); its place along its way; its height the arc's (its height · (1 − (2u − 1)²), u its share of the way, in
// 256ths) plus its heights' from and to by its share; its frame (with more than one) 0 rising, 1 level, 2 falling (never
// back); at its way's end gone: a cannonball on land raises dust (an effect 0x20 at its height to) and on water (the
// ground's class 0xE or 0x13) splashes (0), with their sounds (0xEE98, 0xEA92: the sound's); then the hit at its aim
// (0x62FB90, siege_hit).
bool TownLife::projectile_step(Creature& c) {
	const uint32_t speed = c.look && c.look->speed ? c.look->speed : 1;
	const uint64_t step = (uint64_t(raw_elapsed_) * speed << 12) * 0xD1B71759ULL >> 32 >> 9;
	uint32_t progress = c.way_done + uint32_t(step);
	const uint32_t end = uint32_t(c.way_length) << 16;
	if (progress > end) {
		progress = end;
	}
	c.way_done = progress;
	const int32_t p = int32_t(progress >> 16);
	const int32_t len = c.way_length ? c.way_length : 1;
	const int32_t nx = ((int32_t(c.aim_x) - c.from_x) * p / len + c.from_x) << 16;
	const int32_t ny = ((int32_t(c.aim_y) - c.from_y) * p / len + c.from_y) << 16;
	const uint32_t u = progress / (uint32_t(len) << 8);
	int32_t h;
	if (u > 0x80) {
		const int32_t e = int32_t(u) - 0x80;
		h = (int32_t(c.arc) * e * e) >> 14;
	} else {
		const int32_t e = 0x80 - int32_t(u);
		h = (e * e * int32_t(c.arc)) >> 14;
	}
	uint8_t height = uint8_t(c.arc - uint8_t(h));
	height = uint8_t(height + uint8_t((int32_t(c.height_to) - c.height_from) * p / len + c.height_from));
	uint8_t frame = 0;
	if (c.look->directions.size() > 0 && c.look->directions[c.direction_index()].size() > 1) {
		frame = height > c.rise ? 0 : height == c.rise ? 1 : 2;
		if (frame < c.frame) {
			frame = c.frame;
		}
	}
	if ((nx >> 16) == (c.x >> 16) && (ny >> 16) == (c.y >> 16) && frame == c.frame && height == c.rise) {
		return true;
	}
	if (p == len) {
		const TownCell2 cell = life_pixel_cell(nx >> 16, ny >> 16);
		const uint8_t ground = map_.in(cell[0], cell[1]) ? map_.ground_at(cell[0], cell[1]) : 0;
		const uint32_t type = c.look->params.empty() ? 0 : c.look->params[0];
		if (type == 3) {
			// 0x577099, 0x577114: on the map, its sound (on land 0xEE98, on the water 0xEA92) first.
			const bool water = ground == 0x0E || ground == 0x13;
			if (map_.in(cell[0], cell[1])) {
				sound(water ? 0xEA92 : 0xEE98, nx >> 16, ny >> 16);
			}
			if (water) {
				siege_effect(0, nx, ny, 0x20);
			} else {
				siege_effect((uint32_t(c.height_to) << 16) + 0x20, nx, ny, 0x20);
			}
		}
		if (siege_w_.present) {
			siege_hit(c.aim_x, c.aim_y);  // 0x5771A1: at its aim.
		}
		return false;
	}
	c.x = nx;
	c.y = ny;
	c.frame = frame;
	c.rise = height;
	place(c);
	return true;
}

// The bowmen's, crossbowmen's and musketeers' +0x64 (@fn 0x567730, @fn 0x5626E0, @fn 0x572DC0) at each new frame: at its look's
// shot frames (its second and third parameters, + 1) it holds the frame before for its fourth parameter's frames,
// then shoots at its aim's cell: an army's (to the ground, 8, from 8, or 0x3E high: a town's shooter on the walls or
// a tower) and a town's (from 0x3E to 8); a bowman's arrow (0), burning (4) with groups to come or no town's soldiers
// left; a crossbowman's bolt (1; burning, 5, as a bowman's with their sides the other way round: a game slip
// reproduced; behind fix_game_bugs() a bowman's); a musketeer's ball (2), with its smoke (an effect 0x22 at its
// muzzle, 34 and 22 pixels its way,
// 8 high). Their sounds (0xEE70, 0xEE52, 0xEE84) are the sound's.
uint8_t TownLife::shooter_fire(Creature& c, uint8_t f) {
	if (!c.look || c.look->params.size() < 4) {
		return f;
	}
	const uint32_t a_frame = c.look->params[1];
	const uint32_t b_frame = c.look->params[2];
	if (uint32_t(f) != a_frame + 1 && uint32_t(f) != b_frame + 1) {
		return f;
	}
	if (c.hold == 0) {
		c.hold = uint8_t(c.look->params[3]);
		return uint8_t(f - 1);
	}
	--c.hold;
	if (c.hold != 0) {
		return uint8_t(f - 1);
	}
	const SiegeArmyMemory& a = army();
	const TownCell2 aim = life_pixel_cell(c.aim_x, c.aim_y);
	uint32_t number = ((uint32_t(aim[0]) << 8) + uint32_t(aim[1])) << 16;
	const bool ours = c.look_kind == 0;
	if (ours) {
		if (a.u8(0x6F) != 0xFF) {
			number += 0x808;
		} else {
			switch (c.aim_code) {
			case 0x80: number += 0x808; break;
			case 0x81: case 0x82: case 0x83: number += 0x83E; break;
			case 0x84: number += a.u16(0x242) != 0 ? 0x83E : 0x808; break;
			default: break;
			}
		}
	} else {
		number += 0x3E08;
	}
	const bool town_soldiers = (a.u16(0x232) != 0 && a.u8(0x78) == 0) || a.u16(0x236) != 0 || a.u16(0x23A) != 0 ||
		a.u16(0x23E) != 0;
	const bool army_troops = a.u16(0x21E) != 0 || a.u16(0x222) != 0 || a.u16(0x226) != 0 || a.u16(0x22A) != 0;
	uint8_t type = 0;
	if (c.cls == 9) {
		bool burning;
		if (ours) {
			burning = a.u8(0x6F) != 0xFF || !town_soldiers;
		} else {
			burning = c.look_kind == 1 && !army_troops;
		}
		type = burning ? 4 : 0;
	} else if (c.cls == 0xA) {
		bool burning;
		if (fix_game_bugs()) {
			burning = ours ? a.u8(0x6F) != 0xFF || !town_soldiers : c.look_kind == 1 && !army_troops;
		} else if (c.look_kind == 1) {
			burning = a.u8(0x6F) != 0xFF ||
				!(a.u16(0x232) != 0 || a.u16(0x236) != 0 || a.u16(0x23A) != 0 || a.u16(0x23E) != 0);
		} else {
			burning = c.look_kind == 0 && !army_troops;
		}
		type = burning ? 5 : 1;
	} else {
		type = 2;
	}
	projectile_make(c.x, c.y, number, type);
	if (c.cls == 0xB) {
		// (0x572EE2: the muzzle 34 pixels across and 22 up its way, by the sine table 0x675C98.)
		const double angle = double(c.dir) * 3.14159265358979 / 128.0;
		const int32_t sx = int32_t(std::lround(std::sin(angle) * 65536.0));
		const int32_t cy = int32_t(std::lround(std::cos(angle) * 65536.0));
		const int32_t mx = c.x + 34 * sx;
		const int32_t my = c.y - 22 * cy;
		siege_effect(((number & 0xFF00) << 8) + 0x80022, mx, my, c.dir);
	}
	// 0x5678F5, 0x56289E, 0x572FC4: the shot's sound (the bow's 0xEE70, the crossbow's 0xEE52, the musket's 0xEE84).
	sound(c.cls == 9 ? 0xEE70 : c.cls == 0xA ? 0xEE52 : 0xEE84, c.px(), c.py());
	return f;
}

// @fn 0x62E970 (at the army's tick, 0x6283BF, while it neither goes nor collects): each finished target tower whose time
// has come (its entry's [+0x4], the view's clock) fires at the nearest of the army within 0xAC440 (the view's
// distance from 11 pixels above its cell): its trebuchet (the nearest one, [+0x578], standing), else its shooters,
// else its swordsmen (@fn 0x62EDB0: a cannonball from its top, 17 and 26 pixels the target's way, its cannon's fire (an
// effect 0x25, 0x30 high, its way of 16 and 17 pixels out) and its sound; next in 5 s); one that didn't fire looks
// again half a second on.
void TownLife::towers_fire() {
	const SiegeArmyMemory& a = army();
	if (a.u16(0x242) == 0 || scene_.u8(0x77) == 0) {
		return;
	}
	for (size_t i = 0; i < siege_w_.targets.size() && i < a.u16(0x242) && i < tower_due_.size(); ++i) {
		const auto& t = siege_w_.targets[i];
		if (t.pending != 0) {
			continue;
		}
		uint32_t& due = tower_due_[i];
		if (due > now_) {
			continue;
		}
		const TownCell2 p0 = life_cell_pixel(t.x, t.y);
		const int px = p0[0];
		const int py = p0[1] - 0xB;
		int64_t best = 0x7FFFFFFF;
		const Creature* aim = nullptr;
		auto dist = [&](const Creature& o) {
			const int32_t dx = o.px() - px;
			const int32_t dyc = rows_to_cols(o.py() - py);
			return int64_t(dyc) * dyc + int64_t(dx) * dx;
		};
		if (int32_t(scene_.u16(0x20)) - int32_t(scene_.u16(0x2A)) > 0 && scene_.u8(0x578) < scene_.u16(0x20)) {
			const Creature* tr = creature(uint16_t(scene_.u32(0x1F8 + 4 * size_t(scene_.u8(0x578)))));
			if (tr && tr->state == 0 && dist(*tr) <= 0xAC440) {
				aim = tr;
				best = dist(*tr);
			}
		}
		if (!aim) {
			const int32_t alive = int32_t(scene_.u16(0x1A)) + scene_.u16(0x1C) + scene_.u16(0x1E) - scene_.u16(0x24) -
				scene_.u16(0x26) - scene_.u16(0x28);
			if (alive > 0) {
				static const uint32_t kLists[3] = {0x11C, 0x174, 0x1BC};
				for (uint32_t k = 0; k < 3; ++k) {
					for (uint32_t j = 0; j < scene_.u16(0x1A + 2 * k); ++j) {
						const Creature* o = creature(uint16_t(scene_.u32(kLists[k] + 4 * j)));
						if (o && !o->dying && dist(*o) < best) {
							best = dist(*o);
							aim = o;
						}
					}
				}
				if (best > 0xAC440) {
					aim = nullptr;
				}
			}
			if (!aim && scene_.u16(0x18) != scene_.u16(0x22)) {
				best = 0x7FFFFFFF;
				for (uint32_t j = 0; j < scene_.u16(0x18); ++j) {
					const Creature* o = creature(uint16_t(scene_.u32(0x7C + 4 * j)));
					if (o && !o->dying && dist(*o) < best) {
						best = dist(*o);
						aim = o;
					}
				}
				if (best > 0xAC440) {
					aim = nullptr;
				}
			}
		}
		if (aim) {
			tower_shot(i, px, py, aim->px(), aim->py());
		}
		if (due <= now_) {
			due += 500;
		}
	}
}

void TownLife::tower_shot(size_t i, int px, int py0, int tx, int ty) {
	const int32_t dy = ty - py0;
	const int32_t dx = tx - px;
	const int my = dy > 0 ? py0 + 0x11 : py0 - 0x11;
	const int mx = dx > 0 ? px + 0x1A : px - 0x1A;
	const int32_t ay = std::abs(dy);
	const int32_t ax = std::abs(dx);
	uint8_t dir;
	if (ay > ax) {
		dir = dy > 0 ? (dx > 0 ? 0x70 : 0x90) : (dx > 0 ? 0x10 : 0xF0);
	} else if (3 * ax > 7 * ay) {
		dir = dy > 0 ? (dx > 0 ? 0x50 : 0xB0) : (dx > 0 ? 0x30 : 0xD0);
	} else {
		dir = dy > 0 ? (dx > 0 ? 0x60 : 0xA0) : (dx > 0 ? 0x20 : 0xE0);
	}
	static const int kOff[16][2] = {{0, -16}, {7, -15}, {12, -12}, {16, -6}, {17, 0}, {16, 6}, {12, 12}, {7, 15},
		{0, 16}, {-7, 15}, {-12, 12}, {-16, 6}, {-17, 0}, {-16, -6}, {-12, -12}, {-7, -15}};
	const int sxp = mx + kOff[dir >> 4][0];
	const int syp = my + kOff[dir >> 4][1];
	siege_effect(0x300025, sxp << 16, syp << 16, dir);
	const TownCell2 cell = life_pixel_cell(tx, ty);
	const uint32_t number = ((uint32_t(cell[0]) << 8) + uint32_t(cell[1])) << 16 | 0x3008;
	const uint16_t id = projectile_make(mx << 16, my << 16, number, 3);
	if (Creature* pr = creature(id)) {
		pr->number = number;
	}
	sound(0xEE5C, mx, my);  // 0x62F0F0: its cannon's, at its muzzle.
	tower_due_[i] = now_ + 0x1388;
}

// @fn 0x560CB0: a soldier of the town on the walls at the middle of its cell (x, y) (`mark` its byte in the army's grid),
// a step begun along them or none. Without the army attacking, or in a retreat, it wanders: on a diagonal, turning
// about one time in 32, on along the walls or a quarter turn where they turn (its way too), else back. Else it means
// to stand (s7a) one step farther out than it is when it doesn't show there (0x561140) and means to stand no farther,
// not being a gate's first, or whenever the army collects (those after it pushed on); one standing where it means to,
// past the first 4 steps or a gate's first, means to stand a step nearer when the one before it in the lists (the
// second gate's first when none: a game slip; behind fix_game_bugs() none) stands where it means to or farther. Meaning to stand nearer (past the
// first 4 steps or a gate's first): a step along the walls towards its gate (a quarter turn where they turn) to a
// cell none of the army's grid has, its way along them turned about; meaning to stand farther: with the next one
// meaning to stand no more than one step past it, that one pushed to two steps past it and none; with the next one a
// step past it, none; else a step out along the walls.
bool TownLife::wall_walk(Creature& c, int x, int y, uint8_t mark) {
	const SiegeArmyMemory& a = army();
	const bool head = siege_view_.u32(0xC) == c.id || siege_view_.u32(0x10) == c.id;
	auto step_to = [&](uint8_t way) {
		c.target = way;
		c.s70 = true;
		int nx = x;
		int ny = y;
		cell_step(nx, ny, way);
		soldier_begin(c, nx, ny);
		if (siege_w_.present && siege_attacking() && grid_cell(siege_marks_, map_, nx, ny)) {
			siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] |= mark;  // 0x630CC0
		}
		return true;
	};
	if (!siege_on() || a.u16(0x3A) != 0) {
		c.target |= 0x20;
		if ((rand() & 0x1F) == 0) {
			c.target = uint8_t(c.target + 0x80);
		}
		if (wall_way(x, y, c.target)) {
		} else if (wall_way(x, y, uint8_t(c.target + 0x40))) {
			c.target = uint8_t(c.target + 0x40);
			c.s79 = uint8_t(c.s79 + 0x40);
		} else if (wall_way(x, y, uint8_t(c.target - 0x40))) {
			c.target = uint8_t(c.target + 0xC0);
			c.s79 = uint8_t(c.s79 + 0xC0);
		} else {
			c.target = uint8_t(c.target + 0x80);
		}
		return step_to(c.target);
	}
	const bool spread = (!wall_shows(c, false) && c.s7a <= c.s5a && !head) || a.u8(0x79) != 0;
	if (spread) {
		const uint8_t v = uint8_t(c.s5a + 1);
		if (c.s7a != v) {
			c.s7a = v;
			if (const Creature* n = creature(c.next_id); n && n->s7a <= v) {
				queue_place(c.next_id, uint8_t(v + 1));
			}
		}
	} else if (c.s7a == c.s5a && c.s5a > 0 && (c.s5a > 4 || head)) {
		const Creature* prev = nullptr;
		bool found = false;
		for (uint32_t g = 0; g < 2 && !found; ++g) {
			uint16_t at = uint16_t(siege_view_.u32(0xC + 4 * g));
			for (int k = 0; k < 0x400 && at != 0; ++k) {
				const Creature* o = creature(at);
				if (!o) {
					break;
				}
				if (o->next_id == c.id) {
					prev = o;
					found = true;
					break;
				}
				at = o->next_id;
			}
		}
		if (!found) {
			prev = fix_game_bugs() ? nullptr : creature(uint16_t(siege_view_.u32(0x10)));
		}
		if (!prev || prev->s5a >= prev->s7a) {
			c.s7a = uint8_t(c.s5a - 1);
		}
	}
	if (c.s7a < c.s5a) {
		if (c.s5a <= 4 && !head) {
			return false;
		}
		uint8_t way = uint8_t(c.s79 + 0x80);
		if (wall_way(x, y, way)) {
		} else if (wall_way(x, y, uint8_t(way + 0x40))) {
			way = uint8_t(way + 0x40);
		} else if (wall_way(x, y, uint8_t(way - 0x40))) {
			way = uint8_t(way - 0x40);
		} else {
			return false;
		}
		int nx = x;
		int ny = y;
		cell_step(nx, ny, way);
		if (siege_attacking() && grid_cell(siege_marks_, map_, nx, ny) &&
			siege_marks_[size_t(ny) * size_t(map_.width) + size_t(nx)] >= mark) {
			return false;  // 0x630C40
		}
		c.s79 = uint8_t(way + 0x80);
		return step_to(way);
	}
	if (c.s7a > c.s5a) {
		if (Creature* n = creature(c.next_id)) {
			if (int(c.s5a) + 1 >= int(n->s7a)) {
				const uint8_t v = uint8_t(c.s5a + 2);
				if (n->s7a != v) {
					n->s7a = v;
					if (const Creature* nn = creature(n->next_id); nn && nn->s7a <= v) {
						queue_place(n->next_id, uint8_t(v + 1));
					}
				}
				return false;
			}
			if (n->s5a == uint8_t(c.s5a + 1)) {
				return false;
			}
		}
		if (wall_way(x, y, c.s79)) {
		} else if (wall_way(x, y, uint8_t(c.s79 + 0x40))) {
			c.s79 = uint8_t(c.s79 + 0x40);
		} else if (wall_way(x, y, uint8_t(c.s79 - 0x40))) {
			c.s79 = uint8_t(c.s79 + 0xC0);
		} else {
			return false;
		}
		return step_to(c.s79);
	}
	return false;
}

// 0x55EEF9..0x55F4E0: a swordsman of the town walking free inside it once the army doesn't attack (0x55E8C0's; the
// citizens' walk 0x55C820 at a soldier's pace): its cell and its step's (a game slip: [+0x6C] for both x and y; behind
// fix_game_bugs() [+0x6C], [+0x6E]) off the
// army's grid; turning a quarter's half a frame (its next sequence the walk), gone when it turned more than 3 times one
// way unless it shows on the screen (0x561140); at its step's end the way towards its goal (a new goal after 3 turns
// one way): straight on when it may (or the one ahead comes towards it), standing (5) behind one walking; else its
// wish, its other diagonal or that one's back, then again off the streets; else a new goal and its wish, one of its
// sides at random, back, its wish's back (stuck since then), or it stays facing its way (gone unless it shows). Its
// step walked at its pace (twice as fast running, 6, or 0xB), aside before a cell taken past two thirds of it.
bool TownLife::soldier_wander(Creature& c, uint8_t f, uint32_t walked, const TownCell2& cell, uint8_t mark) {
	if (siege_attacking()) {
		if (grid_cell(siege_marks_, map_, cell[0], cell[1])) {
			siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] &= uint8_t(~mark);
		}
		const int sy = fix_game_bugs() ? c.cell_y : c.cell_x;
		if (grid_cell(siege_marks_, map_, c.cell_x, sy)) {
			siege_marks_[size_t(sy) * size_t(map_.width) + size_t(c.cell_x)] &= uint8_t(~mark);
		}
	}
	if (c.dir != c.target) {
		if (f != c.frame) {
			const int8_t d = int8_t(uint8_t(c.target - c.dir));
			if (d < 0) {
				c.dir = uint8_t(c.dir - 0x20);
				c.right_turns = 0;
				++c.left_turns;
			} else {
				c.dir = uint8_t(c.dir + 0x20);
				c.left_turns = 0;
				++c.right_turns;
			}
			c.frame = f;
			place(c);
		}
		c.next_seq = 2;
		c.countdown = 3;
		if (c.left_turns > 3 || c.right_turns > 3) {
			return wall_shows(c, true);
		}
		return true;
	}
	if (c.done == c.total) {
		if (c.left_turns > 2 || c.right_turns > 2) {
			choose_goal(c);
		}
		const uint8_t sec = wish_dir(c);
		const bool straight = c.wish == c.dir;
		int ax = cell[0];
		int ay = cell[1];
		cell_step(ax, ay, c.dir);
		const Creature* other = walker_at(c, ax, ay);
		auto go = [&](uint8_t to) {
			c.target = to;
			int gx = cell[0];
			int gy = cell[1];
			cell_step(gx, gy, to);
			begin_step(c, gx, gy);
			c.cell_x = uint16_t(gx);
			c.cell_y = uint16_t(gy);
			c.next_seq = 2;
			return true;
		};
		if (straight) {
			if ((other && other->dir == uint8_t(c.dir + 0x80)) || can_go(c, c.dir, true, true)) {
				return go(c.dir);
			}
			if (other && (other->seq == 2 || other->seq == 6)) {
				uint8_t nf = f;
				if (c.seq != 5) {
					nf = anim_start(c, 5);
					if (nf == 0xFF) {
						nf = c.frame;
					}
				}
				c.target = c.dir;
				begin_step(c, ax, ay);
				c.frame = nf;
				place(c);
				return true;
			}
		}
		const uint8_t old = c.dir;
		const uint8_t opposite_sec = uint8_t(sec - 0x80);
		for (int round = 0; round < 2; ++round) {
			if (round == 1) {
				c.street_first = false;
			}
			if (uint8_t(c.wish - 0x80) != c.dir && can_go(c, c.wish, true, true)) {
				const uint8_t to = c.wish;
				c.wish = old;
				if (round == 1) {
					c.street_first = true;
				}
				return go(to);
			}
			if (opposite_sec != c.dir && can_go(c, sec, true, true)) {
				c.wish = old;
				if (round == 1) {
					c.street_first = true;
				}
				return go(sec);
			}
			if (sec != c.dir && can_go(c, uint8_t(sec + 0x80), true, true)) {
				c.wish = old;
				if (round == 1) {
					c.street_first = true;
				}
				return go(uint8_t(sec + 0x80));
			}
		}
		c.street_first = true;
		choose_goal(c);
		wish_dir(c);
		uint8_t to = c.wish;
		bool found = can_go(c, to, true, true);
		if (!found) {
			to = uint8_t(c.wish + ((rand() & 1) << 7) - 0x40);
			found = can_go(c, to, true, true);
		}
		if (!found) {
			to = uint8_t(to + 0x80);
			found = can_go(c, to, true, true);
		}
		if (!found) {
			if (c.stuck != -1) {
				c.stuck = int32_t(now_);
			}
			to = uint8_t(c.wish + 0x80);
			found = can_go(c, to, true, true);
		}
		if (!found) {
			c.target = c.dir;
			c.stuck = -1;
			return wall_shows(c, true);
		}
		c.done = 0;
		c.total = 0;
		return go(to);
	}
	int32_t nx = c.x;
	int32_t ny = c.y;
	if (c.seq == 2 || c.seq == 6 || c.seq == 0x0B) {
		uint32_t m = c.seq == 6 || c.seq == 0x0B ? walked * 2 : walked;
		const uint32_t rest = uint32_t(c.total - c.done);
		if (m > rest) {
			m = rest;
		}
		c.done = uint16_t(c.done + m);
		nx += c.step_x * int32_t(m);
		ny += c.step_y * int32_t(m);
	}
	bool moved = false;
	if ((nx >> 16) != c.px() || (ny >> 16) != c.py()) {
		moved = true;
		const TownCell2 next = life_pixel_cell(int(nx >> 16), int(ny >> 16));
		if (uint32_t(c.done) * 3 > uint32_t(c.total) * 2 && !c.sidestep && !cell_free(next[0], next[1], false, c.id)) {
			begin_step(c, next[0], next[1]);
			if (c.sidestep) {
				return true;
			}
		}
	}
	c.x = nx;
	c.y = ny;
	if (f != c.frame || moved) {
		c.frame = f;
		place(c);
	}
	return true;
}

// @fn 0x55E8C0 for the army's soldiers (`mark` their kind's byte in the army's grid; they stop `lag` down the field from
// its target, `near` the nearest they go; `f5`, `f6` as the game's): its frames at its pace ([+0x86]: their times ·
// 128 / it; 4 times as long for 5, 0xD, 0x18, 0x19), its milliseconds a frame likewise; off the map's edge at the road's
// start while the army goes there, gone (its grid's byte taken and one off its kind's troops, given back to the engine),
// or at the retreat's point, gone (its byte taken); at a cell's middle the next step down the field (0x55FFF0), or standing; the step
// walked when facing its way (twice as fast running, 0xB), turning a look's step a frame. Not yet: what it does at a
// cell (+0x58: the fights, the shots), the town's soldiers, the dying and the dead.
bool TownLife::soldier_walk(Creature& c, uint8_t mark, uint16_t lag, uint16_t near, bool f5, uint8_t f6) {
	const SiegeArmyMemory& a = army();
	if (c.carried != 0) {
		// 0x55E8C9: carrying the pitch. Hit, the pot taken away (after this step) and on as usual; else it holds it,
		// doing nothing else, while the ladder on its gate's other flank has a climber (aiming at that ladder soldier),
		// and lets it finish (its next sequence the walk: gone at its end) when not.
		if (c.dying) {
			c.aim_target = 0;
			doomed_.push_back(c.carried);
		} else {
			if (c.town_side && siege_w_.pitch != 0) {
				const uint32_t ladders[2] = {0x214, 0x210};
				for (uint32_t g = 0; g < 2; ++g) {
					if (siege_view_.u32(0xC + 4 * g) != c.id) {
						continue;
					}
					if (const Creature* l = creature(uint16_t(scene_.u32(ladders[g]))); l && l->foe != 0) {
						c.aim_target = l->id;
						return true;
					}
				}
			}
			if (Creature* e = creature(c.carried)) {
				e->next_seq = 2;
			}
			return true;
		}
	}
	if (f6 == 0) {
		f6 = f5 ? mark : 1;
	}
	const uint8_t before = c.frame;
	uint8_t f = anim_step(c);
	if (f != before && siege_w_.present && c.cls >= 9 && c.cls <= 0xB && !c.dying) {
		f = shooter_fire(c, f);  // (0x55F4EE: the class's +0x64, not falling nor dead.)
	}
	// A town's soldier on the walls walks twice as fast while the army attacks and isn't in a retreat (0x55EA42..).
	const bool hurry = c.seq == 2 && c.town_side && siege_on() && a.u16(0x3A) == 0;
	if (f != before) {
		if (wall_shows(c, false)) {
			walker_footprints(c, c.town_side, c.off_x, c.off_y);  // (0x55E9E4: the class's +0x60, then 0x55D0B0.)
		}
		uint32_t left = c.frame_due > now_ ? c.frame_due - now_ : 0;
		left = (left * c.pace + 0x40) >> 7;
		if (c.seq == 5 || c.seq == 0xD || c.seq == 0x18 || c.seq == 0x19) {
			left <<= 2;
		}
		if (hurry) {
			left >>= 1;
		}
		c.frame_due = now_ + left;
	}
	const uint32_t ms = (elapsed_ << 7) + c.pace / 2;
	uint32_t walked = c.pace ? ms / c.pace : elapsed_;
	if (hurry) {
		walked *= 2;
	}
	const TownCell2 cell = life_pixel_cell(c.px(), c.py());
	const bool ours = !(c.look_kind & 1);
	auto unmark = [&](int x, int y) {
		if (siege_attacking() && grid_cell(siege_marks_, map_, x, y)) {
			siege_marks_[size_t(y) * size_t(map_.width) + size_t(x)] &= uint8_t(~mark);
		}
	};
	if (c.town_side) {
		// 0x55EB31: one on the walls goes when, out of sight and more than 40 steps out, the army attacks, or when no
		// piece of the walls stands near it.
		if (!wall_shows(c, true) && c.s5a > 0x28 && siege_on()) {
			return false;
		}
		if (!walls_near(c, cell[0], cell[1])) {
			return false;
		}
	}
	// 0x55EC5E: lying dead (0xB1), its time from 0xFFFF down by 16 a millisecond of its pace, then gone (its step's
	// cell taken off the army's grid, and its own with a step begun); falling (hit, [+0x58]): the fall (0x91, then lying
	// on its last frame) facing south-west at once (the ladder soldier its own way), with its scream (0xEE48).
	if (c.seq == 0xB1) {
		const uint32_t gone = walked << 4;
		if (c.dead_time == 0) {
			c.dead_time = 0xFFFF;
		} else if (c.dead_time > gone) {
			c.dead_time = uint16_t(c.dead_time - gone);
		} else {
			unmark(c.cell_x, c.cell_y);
			if (c.s70) {
				unmark(cell[0], cell[1]);
				c.s70 = false;
			}
			return false;
		}
		place(c);
		return true;
	}
	if (c.dying) {
		uint8_t nf = f;
		if (c.seq != 0x91) {
			if (c.cls != 0x20) {
				c.target = kSW;
			}
			nf = anim_start(c, 0x91);
			if (nf == 0xFF) {
				nf = c.frame;  // (No fall in its look: the game would show the frame 0xFF.)
			}
			sound(0xEE48, c.px(), c.py());  // 0x55ED6B: its scream.
		}
		c.dir = c.target;
		c.frame = nf;
		place(c);
		return true;
	}
	if (siege_w_.present) {
		// 0x55EDF0..0x55EEB1: the army not attacking (or in a retreat to the retreat's point): only the town's soldiers
		// stay; the swordsmen of the town after it ([+0x59] 0) go once out of the town while the field still leads to the
		// road's start, and walk free inside it (0x55EEF9..).
		const bool retreat_end =
			a.u16(0x3A) != 0 && scene_.u16(0x10) == scene_.u16(0x3E) && scene_.u16(0x12) == scene_.u16(0x40);
		if (!siege_on() || retreat_end) {
			if (!siege_on() && a.u16(0x3A) != 0 && c.look_kind == 1 && scene_.u16(0x10) == scene_.u16(0x36) &&
				scene_.u16(0x12) == scene_.u16(0x38) && !c.town_side && !map_.inside(cell[0], cell[1])) {
				return false;
			}
			if (c.look_kind != 1) {
				return false;
			}
			if (map_.inside(cell[0], cell[1]) && !c.town_side) {
				return soldier_wander(c, f, walked, cell, mark);
			}
		}
	}
	bool moved = false;
	bool standing = false;
	bool shot = false;
	if (siege_w_.present && ours && scene_.u16(0x10) == scene_.u16(0x36)) {
		// 0x55F518..0x55F5CC: the field leading to the road's start, gone off the map's edge, or at the road's start's
		// cell, which the game checks against the start's x three times (its y, a game slip: kept, it changes the army's
		// troops now); its grid's byte taken (0x630D40) and its kind's troops one less, while any (0x55F5C4, given back
		// to the engine: take_siege_writes).
		const uint16_t rx = scene_.u16(0x36);
		const bool at_start = scene_.u16(0x12) == rx && cell[0] == rx && cell[1] == rx;
		const bool off = scene_.u16(0x12) == scene_.u16(0x38) &&
			(cell[0] > map_.width - 3 || cell[0] < 1 || cell[1] > map_.height - 5 || cell[1] < 4);
		if (at_start || off) {
			unmark(cell[0], cell[1]);
			if (c.cls >= 8 && c.cls <= 0xB) {
				const size_t k = size_t(c.cls - 8);
				uint16_t& troops = siege_w_.army.u16(0x21E + 4 * uint32_t(k));
				if (troops != 0) {
					--troops;
					++siege_writes_.troops_off[k];
				}
			}
			return false;
		}
	}
	if (c.done == c.total) {
		uint16_t d = 0;
		if (siege_w_.present) {
			// [+0x80]: how near the ram's reach.
			if (c.s60) {
				c.near = 0;
			} else {
				int reach = 0xFFFF;
				if (const Creature* ram = creature(uint16_t(scene_.u32(0x574)))) {
					const TownCell2 rc = life_pixel_cell(ram->px(), ram->py());
					reach = cell_distance(int(int16_t(a.u16(0x8))), int(int16_t(a.u16(0xA))), rc[0], rc[1]);
				}
				c.near = uint16_t(reach);
				if (reach > 0x19 && a.u8(0x78) == 0) {
					c.near = 0x19;
				}
			}
			d = siege_distance(cell[0], cell[1]);
		}
		if (ours && scene_.u16(0x10) == scene_.u16(0x3E) && scene_.u16(0x12) == scene_.u16(0x40) &&
			cell[0] == scene_.u16(0x3E) && cell[1] == scene_.u16(0x40)) {
			unmark(cell[0], cell[1]);
			return false;
		}
		if (cell[0] != c.cell_x || cell[1] != c.cell_y) {
			soldier_begin(c, c.cell_x, c.cell_y);
			moved = true;
		} else {
			// +0x58, what it does at the cell (`close`: at its `near`, or within `lag` as a ladder soldier): the
			// shooters' 0x561520 (1 or 4 a shot: 0x560970; 3 it only faces its aim), the swordsman's 0x577FB0, the
			// ladder soldier's 0x5719A0; the prince's nothing (@fn 0x56AA20: his +0x58, 0: on down the field).
			const bool close = d == near || (d <= lag && c.cls == 0x20);
			uint8_t act = 0;
			if (c.town_side) {
				// 0x55F6AC: one on the walls steps along them (0x560CB0), or else aims and shoots as `close` (its
				// +0x58: 1 or 4 a shot, else it stands).
				if (wall_walk(c, cell[0], cell[1], mark)) {
					act = 2;
				} else {
					act = c.cls >= 9 && c.cls <= 0xB ? shooter_choice(c, true) : 0;
					if (act != 1 && act != 4) {
						act = 3;
					}
				}
			} else if (c.cls >= 9 && c.cls <= 0xB) {
				act = shooter_choice(c, close);
			} else if (c.cls == 8 && c.foe == 0) {
				// The swordsman (0x55F722): its +0x58, 0x577FB0 (1 a blow, as a shot: 0x560970).
				act = sword_choice(c);
			} else if (c.cls == 8) {
				// Called up a ladder ([+0x8C]): its way there (0x579380); none, then (0x55F750) with the ladder soldier
				// not taken and a defender at its top it goes as near as it can ([+0x80] 0), and, the army not through
				// the walls, has the field go to that flank (seeded inside the gate, the tents).
				act = sword_to_ladder(c);
				if (act == 0) {
					if (const Creature* f = creature(c.foe)) {
						if (f->foe == 0 && ladder_defended(*f)) {
							c.near = 0;
						}
						if (a.u8(0x78) == 0) {
							const uint32_t k = (f->number >> 7) & 1;
							if (scene_.u16(0x10) != a.u16(0x5CA + 2 * k) || scene_.u16(0x12) != a.u16(0x5CE + 2 * k)) {
								flow_target(a.u16(0x5CA + 2 * k), a.u16(0x5CE + 2 * k), false);
								if (map_.in(a.u16(0xC), a.u16(0xE))) {
									const uint16_t tx = scene_.u16(0x10);
									const uint16_t ty = scene_.u16(0x12);
									scene_.u16(0x10) = a.u16(0xC);
									scene_.u16(0x12) = a.u16(0xE);
									flow_seed(false);  // 0x62B960
									scene_.u16(0x10) = tx;
									scene_.u16(0x12) = ty;
								}
								siege_tents(true);
							}
						}
					}
				}
			} else if (c.cls == 0x20) {
				act = ladder_choice(c, close);
				if (act == 0 && a.u8(0x6F) == 0xFF && a.u16(0x42) < a.u16(0x44) && a.u16(0x3A) == 0 &&
					a.u16(0x3C) == 0 && d < 0x14) {
					// 0x55F843: near its flank (within 20 down the field, arrived, neither retreating nor collecting) it
					// has the field go to that flank (seeded inside the gate, the tents).
					const uint32_t k = (c.number >> 7) & 1;
					if (scene_.u16(0x10) != a.u16(0x5CA + 2 * k) || scene_.u16(0x12) != a.u16(0x5CE + 2 * k)) {
						flow_target(a.u16(0x5CA + 2 * k), a.u16(0x5CE + 2 * k), false);
						if (map_.in(a.u16(0xC), a.u16(0xE))) {
							const uint16_t tx = scene_.u16(0x10);
							const uint16_t ty = scene_.u16(0x12);
							scene_.u16(0x10) = a.u16(0xC);
							scene_.u16(0x12) = a.u16(0xE);
							flow_seed(false);  // 0x62B960
							scene_.u16(0x10) = tx;
							scene_.u16(0x12) = ty;
						}
						siege_tents(true);
					}
				}
			}
			if (act == 2) {
				moved = true;
			} else if (act == 1 || act == 4) {
				f = shooter_aim(c, act == 4);
				shot = true;
			} else if (act == 0) {
				moved = soldier_downhill(c, cell[0], cell[1], near, mark, f6, lag);
				standing = !moved;
			} else {
				standing = true;
			}
		}
		const auto has = [&](int id) { return seq_index(*c.look, id) >= 0; };
		if (shot) {
		} else if (moved) {
			switch (c.seq) {
			case 0x02:
				if (f5) {
					f = anim_start(c, has(0x8C) ? 0x8C : 0x0B);
					c.total = 1;
					c.done = 0;
				}
				break;
			case 0x05: case 0xA4: case 0xB2: case 0xCC:
				f = f5 ? anim_start(c, has(0x8C) ? 0x8C : 0x0B) : anim_start(c, 2);
				break;
			case 0x0B:
			case 0x0D: case 0x0F: case 0x14: case 0xAC: case 0xCE:
				if (f5) {
					if (c.seq != 0x0B) {
						f = anim_start(c, 0x0B);
					}
				} else if (has(0x13)) {
					f = anim_start(c, 0x13);
				} else if (has(0x12) || has(0x0C)) {
					f = anim_start(c, has(0x12) ? 0x92 : 0xEC);
					c.next_seq = 0xCC;
					c.total = 1;
					c.done = 0;
				} else {
					f = anim_start(c, 2);
					c.total = 1;
					c.done = 0;
				}
				break;
			case 0x10: case 0xAE:
				f = anim_start(c, 0xEE);
				c.total = 1;
				c.done = 0;
				break;
			case 0x13:
				if (f5) {
					f = anim_start(c, 0x0B);
				}
				break;
			default: break;
			}
			if (c.s70 && (c.seq == 2 || c.seq == 0x0B || c.seq == 0x13)) {
				unmark(cell[0], cell[1]);
				if (c.town_side) {
					// 0x55FB87: one on the walls a step farther out going its way along them, else nearer (a byte:
					// past its gate 255, far out, and gone when out of sight; behind fix_game_bugs() not below 0).
					if (c.target == c.s79) {
						c.s5a = uint8_t(c.s5a + 1);
					} else if (c.s5a != 0 || !fix_game_bugs()) {
						c.s5a = uint8_t(c.s5a - 1);
					}
				}
				c.s70 = false;
			}
		} else if (standing) {
			c.total = 1;
			c.done = 0;
			switch (c.seq) {
			case 0x02: case 0x05: case 0xA4: case 0xB2: case 0xCC:
				f = anim_start(c, 5);
				break;
			case 0x0B: case 0x0D: case 0x0F: case 0x13: case 0x14: case 0xAC: case 0xCE:
				if (has(0x0D)) {
					f = anim_start(c, 0x0D);
				} else {
					f = anim_start(c, has(0x12) ? 0x92 : 0xEC);
					c.next_seq = 0xCC;
				}
				break;
			case 0x10: case 0xAE:
				f = anim_start(c, 0xEE);
				break;
			default: break;
			}
		}
	}
	// 0x55FCF3: the step walked while facing its way.
	int32_t x = c.x;
	int32_t y = c.y;
	if (c.dir == c.target && (c.seq == 2 || c.seq == 0x13 || c.seq == 0x0B)) {
		uint32_t m = c.seq == 0x0B ? walked * 2 : walked;
		const uint32_t left = uint32_t(c.total) - c.done;
		if (m > left) {
			m = left;
		}
		c.done = uint16_t(c.done + m);
		x += c.step_x * int32_t(m);
		y += c.step_y * int32_t(m);
	}
	if ((x >> 16) == (c.x >> 16) && (y >> 16) == (c.y >> 16) && f == c.frame) {
		c.x = x;
		c.y = y;
		return true;
	}
	c.x = x;
	c.y = y;
	if (c.dir != c.target && c.frame != f && c.seq != 0x8E && c.seq != 0xEE) {
		turn_towards(c.dir, c.target, c.look->directions.size());
	}
	c.frame = f;
	place(c);
	return true;
}

// The siege's soldiers' own steps (each class's +0x14), which say how far behind down the army's field each stops
// (`lag`, at least `near`) and walk it (0x55E8C0):
//   the swordsman (@fn 0x577950, its step): a patrol watches its road (0x5790B0: to come); a town's soldier (`_blau`) walks with
//   f5 (and f6 while the ransom is paid); marching to the camp, behind by the arrival's share of the road's start's
//   distance ([+0x42] − [+0x44]) / ([+0x66] − [+0x44]); in the ransom's first part ([+0x3C] above half + 0x100) by its
//   share of the gate's (or the start's) distance; arriving with groups by its share after half the groups' stretch
//   (at most 0x100), with f5; beaten, with f5; with a foe, by the arrival's share; else 12 + the arrival's share of the
//   start's distance less 12, stopping at 12; retreating or collecting the ransom, to the target;
//   the bowmen, crossbowmen and musketeers (@fn 0x5674F0, @fn 0x5624C0, @fn 0x572BA0, their steps): to the camp the same, to the road's start
//   straight, at the retreat's point the ransom's share, else 8 + the arrival's share (or the groups') of the start's
//   distance less 8, stopping at 8;
//   the ladder soldier (@fn 0x5710A0, its step) and the prince (@fn 0x56A7F0: his step): to the camp the same, to the road's start
//   straight (the prince with f5), at the retreat's point the ransom's share, else the arrival's (or the groups') share
//   of the start's distance less 16 for the prince, + 16 and stopping at 16 (the ladder soldier at least 10 with groups).
bool TownLife::soldier_step(Creature& c) {
	if (!c.look) {
		return true;
	}
	const SiegeArmyMemory& a = army();
	const bool besieged = siege_on();  // (0x633AE0: the army there and attacking.)
	auto distance_of = [&](int x, int y) { return uint32_t(siege_distance(x, y)); };
	const uint32_t half = uint32_t(a.u16(0x68)) >> 1;
	if (c.cls == 8) {
		if (c.patrol) {
			return patrol_step(c);
		}
		if (const Creature* f = creature(c.foe); f && f->foe == c.id) {
			return true;  // (0x5779AA: up the ladder, shown by the ladder soldier: still.)
		}
		if (!besieged ||
			(a.u16(0x3A) != 0 && scene_.u16(0x10) == scene_.u16(0x3E) && scene_.u16(0x12) == scene_.u16(0x40))) {
			return soldier_walk(c, 2, 0, 1, false, 0);
		}
		if (c.look_kind & 1) {
			return soldier_walk(c, 2, 0, 1, true, a.u8(0x79) != 0 ? 1 : 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x14) && scene_.u16(0x12) == scene_.u16(0x16)) {
			const uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
			const uint32_t span = uint32_t(a.u16(0x66)) - a.u16(0x44);
			const uint32_t lag = span ? uint32_t(int32_t(a.u16(0x42)) - int32_t(a.u16(0x44))) * d / span : 0;
			return soldier_walk(c, 2, uint16_t(lag), 1, false, 0);
		}
		if (int32_t(a.u16(0x3C)) > int32_t(half) + 0x100) {
			const uint32_t d = a.u16(0x8) == 0xFFFF ? distance_of(scene_.u16(0x36), scene_.u16(0x38))
													: distance_of(a.u16(0x8), a.u16(0xA));
			const uint32_t lag = half ? (uint32_t(a.u16(0x3C)) - half - 0x100) * d / half : 0;
			return soldier_walk(c, 2, uint16_t(lag), 1, false, 0);
		}
		if (a.u16(0x3A) != 0 || a.u16(0x3C) != 0) {
			return soldier_walk(c, 2, 0, 1, false, 0);
		}
		if (a.u8(0x6F) != 0xFF) {
			const uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
			const uint32_t g = a.u16(0x254 + 8 * size_t(a.u8(0x6F)));
			const uint32_t part = std::min<uint32_t>(uint32_t(int32_t(a.u16(0x44)) - int32_t(g)) >> 1, 0x100);
			if (a.u16(0x42) > g + part) {
				const uint32_t span = uint32_t(a.u16(0x66)) - g - part;
				const uint32_t lag = span ? (uint32_t(a.u16(0x42)) - g - part) * d / span : 0;
				return soldier_walk(c, 2, uint16_t(lag), 1, true, 0);
			}
			return soldier_walk(c, 2, 0, 1, true, 0);
		}
		if (a.u8(0x78) != 0) {
			return soldier_walk(c, 2, 0, 1, true, 0);
		}
		const uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
		if (c.foe != 0) {
			const uint32_t lag = a.u16(0x66) ? uint32_t(a.u16(0x42)) * d / a.u16(0x66) : 0;
			return soldier_walk(c, 2, uint16_t(lag), 1, false, 0);
		}
		const uint32_t m = std::min<uint32_t>(d, 0xC);
		const uint32_t lag = (a.u16(0x66) ? (d - m) * a.u16(0x42) / a.u16(0x66) : 0) + 0xC;
		return soldier_walk(c, 2, uint16_t(lag), 0xC, false, 0);
	}
	if (c.cls >= 9 && c.cls <= 0xB) {
		if (!besieged) {
			return soldier_walk(c, 1, 0, 1, false, 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x14) && scene_.u16(0x12) == scene_.u16(0x16)) {
			const uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
			const uint32_t span = uint32_t(a.u16(0x66)) - a.u16(0x44);
			const uint32_t lag = span ? uint32_t(int32_t(a.u16(0x42)) - int32_t(a.u16(0x44))) * d / span : 0;
			return soldier_walk(c, 1, uint16_t(lag), 1, false, 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x36) && scene_.u16(0x12) == scene_.u16(0x38)) {
			return soldier_walk(c, 1, 0, 1, false, 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x3E) && scene_.u16(0x12) == scene_.u16(0x40)) {
			if (int32_t(a.u16(0x3C)) <= int32_t(half) + 0x100) {
				return soldier_walk(c, 1, 0, 1, false, 0);
			}
			const uint32_t d = a.u16(0x8) == 0xFFFF ? distance_of(scene_.u16(0x36), scene_.u16(0x38))
													: distance_of(a.u16(0x8), a.u16(0xA));
			const uint32_t lag = half ? (uint32_t(a.u16(0x3C)) - half - 0x100) * d / half : 0;
			return soldier_walk(c, 1, uint16_t(lag), 1, false, 0);
		}
		uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
		d -= std::min<uint32_t>(d, 8);
		uint32_t lag = 0;
		if (a.u8(0x6F) == 0xFF) {
			lag = a.u16(0x66) ? uint32_t(a.u16(0x42)) * d / a.u16(0x66) : 0;
		} else {
			const uint32_t g = a.u16(0x254 + 8 * size_t(a.u8(0x6F)));
			const uint32_t part = std::min<uint32_t>(uint32_t(int32_t(a.u16(0x44)) - int32_t(g)) >> 1, 0x100);
			if (a.u16(0x42) > g + part) {
				const uint32_t span = uint32_t(a.u16(0x66)) - g - part;
				lag = span ? (uint32_t(a.u16(0x42)) - g - part) * d / span : 0;
			}
		}
		return soldier_walk(c, 1, uint16_t(lag + 8), 8, false, 0);
	}
	if (c.cls == 0x20 || c.cls == 0x23) {
		const bool ladder = c.cls == 0x20;
		const uint8_t mark = ladder ? 4 : 1;
		if (!besieged) {
			return soldier_walk(c, mark, 0, 1, false, 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x14) && scene_.u16(0x12) == scene_.u16(0x16)) {
			const uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
			const uint32_t span = uint32_t(a.u16(0x66)) - a.u16(0x44);
			const uint32_t lag = span ? uint32_t(int32_t(a.u16(0x42)) - int32_t(a.u16(0x44))) * d / span : 0;
			return soldier_walk(c, mark, uint16_t(lag), 1, false, 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x36) && scene_.u16(0x12) == scene_.u16(0x38)) {
			if (a.u8(0x79) != 0) {
				return soldier_walk(c, mark, 0, 1, false, 0);
			}
			return soldier_walk(c, mark, 0, 1, true, ladder ? 1 : 0);
		}
		if (scene_.u16(0x10) == scene_.u16(0x3E) && scene_.u16(0x12) == scene_.u16(0x40)) {
			// (0x571219, 0x56A921: the ransom's share by ([+0x3C] − [+0x68] / 2 + 0x100) / (([+0x68] + 0x200) / 2).)
			const uint32_t d = a.u16(0x8) == 0xFFFF ? distance_of(scene_.u16(0x36), scene_.u16(0x38))
													: distance_of(a.u16(0x8), a.u16(0xA));
			const uint32_t over = (uint32_t(a.u16(0x68)) + 0x200) >> 1;
			const uint32_t lag = over ? uint32_t(int32_t(a.u16(0x3C)) - int32_t(half) + 0x100) * d / over : 0;
			return soldier_walk(c, mark, uint16_t(lag), 1, false, 0);
		}
		uint32_t d = distance_of(scene_.u16(0x36), scene_.u16(0x38));
		if (!ladder) {
			d -= std::min<uint32_t>(d, 0x10);
		}
		uint32_t lag = 0;
		if (a.u8(0x6F) == 0xFF) {
			lag = a.u16(0x66) ? uint32_t(a.u16(0x42)) * d / a.u16(0x66) : 0;
			if (ladder) {
				return soldier_walk(c, mark, uint16_t(lag), 1, false, lag > 1 ? 0 : 4);
			}
		} else {
			const uint32_t g = a.u16(0x254 + 8 * size_t(a.u8(0x6F)));
			const uint32_t part = std::min<uint32_t>(uint32_t(int32_t(a.u16(0x44)) - int32_t(g)) >> 1, 0x100);
			if (a.u16(0x42) > g + part) {
				const uint32_t span = uint32_t(a.u16(0x66)) - g - part;
				lag = span ? (uint32_t(a.u16(0x42)) - g - part) * d / span : 0;
			}
			if (ladder) {
				return soldier_walk(c, mark, uint16_t(std::max<uint32_t>(lag, 0xA)), 1, false, 0);
			}
		}
		return soldier_walk(c, mark, uint16_t(lag + 0x10), 0x10, false, 0);
	}
	return true;
}

// @fn 0x5790B0: a patrol watching one of the other roads ([+0x89] k: the road k / 2's way [+0x74 + k / 2]): it walks that
// way a cell after another (its next cell in its way at each cell's middle, 0x560750; at most 500 ms of a frame) and
// at its watch point ([+0x56 + 2·k], [+0x5E + 2·k]) stands (5); in a retreat it turns about (2 again) and walks back
// to its road's end ([+0x46 + 2·k], [+0x4E + 2·k]), where it goes (its grid's byte taken); turning a look's step a
// frame. Without the siege, gone.
bool TownLife::patrol_step(Creature& c) {
	const SiegeArmyMemory& a = army();
	if (!siege_w_.present) {
		return false;
	}
	uint8_t f = c.frame;
	int32_t x = c.x;
	int32_t y = c.y;
	const uint32_t k = c.patrol_k;
	if (a.u16(0x3A) != 0 && c.target == scene_.u8(0x74 + k / 2)) {
		c.target = uint8_t(c.target + 0x80);
		f = anim_start(c, 2);
		c.done = 0;
		c.total = 0;
	} else if (c.seq == 2) {
		f = anim_step(c);
		if (c.dir != c.target) {
			if (f != c.frame) {
				turn_towards(c.dir, c.target, c.look->directions.size());
				c.frame = f;
				place(c);
			}
			return true;
		}
		uint32_t ms = std::min<uint32_t>(raw_elapsed_, 0x1F4);
		if (uint32_t(c.done) + ms >= c.total) {
			ms = uint32_t(c.total) - c.done;
			const TownCell2 cell = life_pixel_cell(c.px(), c.py());
			if (cell[0] == scene_.u16(0x56 + 2 * k) && cell[1] == scene_.u16(0x5E + 2 * k) && a.u16(0x3A) == 0) {
				f = anim_start(c, 5);
			} else if (cell[0] == scene_.u16(0x46 + 2 * k) && cell[1] == scene_.u16(0x4E + 2 * k) && a.u16(0x3A) != 0) {
				if (siege_attacking() && grid_cell(siege_marks_, map_, cell[0], cell[1])) {
					siege_marks_[size_t(cell[1]) * size_t(map_.width) + size_t(cell[0])] &= uint8_t(~2u);
				}
				return false;
			} else {
				int nx = cell[0];
				int ny = cell[1];
				cell_step(nx, ny, c.target);
				soldier_begin(c, nx, ny);
			}
		} else {
			c.done = uint16_t(c.done + ms);
		}
		x += c.step_x * int32_t(ms);
		y += c.step_y * int32_t(ms);
	}
	if ((x >> 16) == (c.x >> 16) && (y >> 16) == (c.y >> 16) && f == c.frame) {
		c.x = x;
		c.y = y;
		return true;
	}
	c.x = x;
	c.y = y;
	c.frame = f;
	place(c);
	return true;
}

// A trebuchet's (0x564AC0) or the ram's (0x5743A0) step.
bool TownLife::engine_step(Creature& c) {
	return c.cls == 0x15 ? trebuchet_step(c) : ram_step(c);
}

// @fn 0x575730: the cell two steps the way `dir` from (x, y) a piece of a gate (its object's class 0x2F) within 10 of
// the attacked gate's cell (0x630760): the ram there to batter it.
bool TownLife::ram_at_gate(int x, int y, uint8_t dir) const {
	cell_step(x, y, dir);
	cell_step(x, y, dir);
	return map_.in(x, y) && map_.object_at(x, y) == kGateClass && army_gate_distance(x, y) < 0xA;
}

// @fn 0x575810 (the ram's animation's +0x8, at a sequence's end): a blow's end with the army retreating or through the
// walls: walking (2), back along its road from the point before (phase 1), its step's time begun again.
void TownLife::ram_sequence_end(Creature& c) {
	const SiegeArmyMemory& a = army();
	if (c.seq != 0x0F || (a.u16(0x3A) == 0 && a.u8(0x78) == 0)) {
		return;
	}
	c.next_seq = 2;
	if (c.phase == 0) {
		c.phase = 1;
		--c.road_point;
		engine_road_way(c, c.px(), c.py());
	}
	c.done = 0;
}

// @fn 0x5743A0: the ram's step (mode 19). Wrecked ([+0x2C]: by a town's swordsman, 0x577CB0): its fire put out, its
// explosion (0x23, 11 up), its wreck (0xC2) fading after 2 s, five splinters (their sound 0xEA7E), its cells out of the
// army's grid, gone at once. At its blow's frame 6 dust at its head (0x80020, 26 pixels its way across and 5 down or 27
// up; its sound 0xEE7A). Else once a frame (255 times while it catches up its [+0x30], hidden, with no time after the
// first), walking (2): with the army retreating or through the walls, back along its road (phase 1); at its goal
// (either way past it) the next point of its road in (its time caught up no more at the last), or back down to its
// first point and gone; its step's time on, its [+0x30] caught up to its step's end; moving on its step · the ms, at
// each step's end at the middle of its cell. Into a new cell: its four cells taken there (0x10; not nearer the gate
// than its share of the arrival, the army's [+0x42] / [+0x66] of the road's start's distance, measured at its old
// fourth cell; the two cells ahead on its diagonal too, but at its goal's cell); on its road the gate two steps ahead
// (0x575730) stops it: battering (0xF), or back along its road with the army retreating or through. Taken: there; else
// back where it was with its time (its frame kept but a 0). Turning a 0x20 to its way at each frame of its animation
// while it walks (at once while it catches up). Then its smoke and fire as a trebuchet's (engine_smoke_fire).
bool TownLife::ram_step(Creature& c) {
	if (!siege_w_.present) {
		return false;
	}
	const SiegeArmyMemory& a = army();
	int32_t x16 = c.x;
	int32_t y16 = c.y;
	uint8_t dir = c.dir;
	int32_t ms = int32_t(std::min<uint32_t>(raw_elapsed_, 0x3E8));
	uint8_t counter = 0;
	uint8_t f = anim_step(c, &counter);
	const bool stepped = counter != 0;
	if (c.state != 0) {
		if (c.fire != 0) {
			doomed_.push_back(c.fire);
			c.fire = 0;
		}
		siege_effect(0xB0023, c.x, c.y, kNE);
		siege_fade(siege_effect(0xC2, c.x, c.y, kNE), 2000, -0x80);
		for (int k = 0; k < 5; ++k) {
			splinter_make(c.x, c.y, uint8_t(rand()));
		}
		sound(0xEA7E, c.px(), c.py());  // 0x57451B: its wreck's.
		engine_marks(c.cell_x, c.cell_y, 0x10, false);
		return false;
	}
	if (f == 6 && c.frame != 6) {
		sound(0xEE7A, c.px(), c.py());  // 0x57460B: its blow's.
		// 0x5745F7: its blow's dust at its head.
		const int32_t hx = c.dir < 0x80 ? c.x + 0x1A0000 : c.x - 0x1A0000;
		const int32_t hy = c.dir == 0x60 || c.dir == 0xA0 ? c.y + 0x50000 : c.y - 0x1B0000;
		siege_effect(0x80020, hx, hy, kNE);
	}
	const uint8_t n = c.until != 0 ? 0xFF : 1;
	if (c.until != 0) {
		c.catching = true;
	}
	auto catch_up = [&](bool turn) {
		// 0x574837 / 0x5748DC: its [+0x30] taken up to its step's end (half the step's rest at a step's start).
		if (c.done < c.total && c.until > 0) {
			if (c.until + c.done > c.total) {
				if (c.done == 0) {
					const int32_t half = int32_t(uint32_t(int32_t(c.total) - ms) >> 1);
					c.until = uint32_t(int32_t(c.until) - half);
					ms += half;
					c.done = uint16_t(c.done + ms);
				} else {
					c.until = c.until - c.total + c.done;
					ms += int32_t(c.total) - int32_t(c.done);
					c.done = c.total;
				}
			} else {
				ms += int32_t(c.until);
				c.done = uint16_t(c.done + c.until);
				c.until = 0;
				if (turn) {
					dir = c.heading;
				}
			}
		}
	};
	auto back_time = [&]() {
		// Its step's time back by the ms (its whole step added when they are more).
		const uint16_t was = c.done;
		c.done = uint32_t(ms) > uint32_t(was) ? uint16_t(c.total - uint16_t(ms) + was) : uint16_t(was - uint16_t(ms));
	};
	uint8_t i = 0;
	do {
		if (i != 0) {
			ms = 0;
		}
		const int32_t prev_x16 = x16;
		const int32_t prev_y16 = y16;
		const int px = int(uint32_t(x16) >> 16);
		const int py = int(uint32_t(y16) >> 16);
		if (c.seq == 2) {
			if (c.phase == 0 && (a.u16(0x3A) > 0 || a.u8(0x78) != 0) && c.until == 0) {
				c.phase = 1;
				--c.road_point;
				engine_road_way(c, px, py);
				if (c.done > 0) {
					c.done = uint16_t(c.total - c.done);
				}
			}
			const bool x_there = (c.step_x > 0 && px >= c.goal_x) || (c.step_x < 0 && px <= c.goal_x);
			const bool y_there = (c.step_y > 0 && py >= c.goal_y) || (c.step_y < 0 && py <= c.goal_y);
			if (x_there || y_there) {
				// 0x574796: at its goal.
				if (c.phase != 0) {
					if (c.road_point == 0) {
						// 0x575199: gone off the map (its cells out of the grid, its fire out).
						engine_marks(c.cell_x, c.cell_y, 0x10, false);
						if (c.fire != 0) {
							doomed_.push_back(c.fire);
							c.fire = 0;
						}
						return false;
					}
					--c.road_point;
				} else {
					const size_t in_count = town_.nodes.size() > 1 && c.road < town_.nodes[1].size()
						? town_.nodes[1][c.road].size()
						: 0;
					if (uint32_t(c.road_point) != uint32_t(in_count - 1)) {
						++c.road_point;
						if (uint32_t(c.road_point) == uint32_t(in_count - 1)) {
							c.until = 0;
							ms = 0;
						}
					}
				}
				x16 = int32_t(uint32_t(c.goal_x) << 16);
				y16 = int32_t(uint32_t(c.goal_y) << 16);
				engine_road_way(c, c.goal_x, c.goal_y);
				c.done = uint16_t(c.done + ms);
				catch_up(true);
				if (c.done >= c.total) {
					ms += int32_t(c.total) - int32_t(c.done);
					c.done = 0;
				}
			} else {
				// 0x5748CB: on its way, at its step's end at its cell's middle.
				c.done = uint16_t(c.done + ms);
				catch_up(false);
				if (c.done >= c.total) {
					ms += int32_t(c.total) - int32_t(c.done);
					x16 += c.step_x * ms;
					y16 += c.step_y * ms;
					c.done = 0;
					const TownCell2 at = life_pixel_cell(int(uint32_t(x16) >> 16), int(uint32_t(y16) >> 16));
					const TownCell2 mid = life_cell_pixel(at[0], at[1]);
					x16 = int32_t(uint32_t(mid[0]) << 16);
					y16 = int32_t(uint32_t(mid[1]) << 16);
				} else {
					x16 += c.step_x * ms;
					y16 += c.step_y * ms;
				}
			}
		}
		// 0x5749DC: into a new cell.
		const int nx = int(uint32_t(x16) >> 16);
		const int ny = int(uint32_t(y16) >> 16);
		TownCell2 cell = life_pixel_cell(nx, ny);
		if (cell[0] != c.cell_x || cell[1] != c.cell_y) {
			const int ox = c.cell_x;
			const int oy = c.cell_y;
			bool free = true;
			engine_marks(ox, oy, 0x10, false);
			int fx = ox;
			int fy = oy;
			cell_step(fx, fy, kNW);
			cell_step(fx, fy, 0x40);
			cell_step(fx, fy, kNW);
			if (a.u16(0x66) != 0) {
				// (Its old fourth cell's distance from the gate against its share of the arrival.)
				const uint32_t share = uint32_t(a.u16(0x42)) * army_gate_distance(a.u16(0x36), a.u16(0x38)) / a.u16(0x66);
				if (army_gate_distance(fx, fy) < share) {
					free = false;
				}
			}
			if (c.phase == 0 && ram_at_gate(ox, oy, c.heading)) {
				dir = c.heading;
				if (a.u16(0x3A) == 0 && a.u8(0x78) == 0) {
					f = anim_start(c, 0x0F);
				} else {
					c.phase = 1;
					--c.road_point;
					engine_road_way(c, nx, ny);
					back_time();
					if (c.done > 0) {
						c.done = uint16_t(c.total - c.done);
					}
					ms = 0;
				}
				free = false;
				c.until = 0;
			}
			int tx = cell[0];
			int ty = cell[1];
			free = free && !army_mark_at(tx, ty, 1);
			cell_step(tx, ty, kNW);
			free = free && !army_mark_at(tx, ty, 1);
			cell_step(tx, ty, 0x40);
			free = free && !army_mark_at(tx, ty, 1);
			cell_step(tx, ty, kNW);
			free = free && !army_mark_at(tx, ty, 1);
			if (cell != life_pixel_cell(c.goal_x, c.goal_y)) {
				int ex = tx;
				int ey = ty;
				uint8_t s1 = 0;
				uint8_t s2 = 0;
				switch (c.heading) {
				case 0x20: s1 = 0x40; s2 = kNW; break;
				case 0x60: ex = cell[0]; ey = cell[1]; s1 = 0x40; s2 = kSW; break;
				case 0xA0: ex = cell[0]; ey = cell[1]; s1 = 0xC0; s2 = kSE; break;
				case 0xE0: s1 = 0xC0; s2 = kNE; break;
				default: break;
				}
				if (s1 != 0) {
					cell_step(ex, ey, s1);
					free = free && !army_mark_at(ex, ey, 1);
					cell_step(ex, ey, s2);
					free = free && !army_mark_at(ex, ey, 1);
				}
			}
			if (free) {
				c.cell_x = uint16_t(cell[0]);
				c.cell_y = uint16_t(cell[1]);
			} else {
				// 0x574E77: back where it was, its time with it.
				cell = {ox, oy};
				c.cell_x = uint16_t(ox);
				c.cell_y = uint16_t(oy);
				back_time();
				x16 = prev_x16;
				y16 = prev_y16;
				c.until = 0;
				if (f != 0) {
					f = c.frame;
				}
			}
			engine_marks(cell[0], cell[1], 0x10, true);
		}
		// 0x574F89: its turn.
		const uint32_t left = c.until;
		if (c.until == 0 && !c.catching) {
			if (stepped && c.heading != dir && c.seq == 2) {
				dir = uint8_t(uint8_t(c.heading - dir) < 0x80 ? dir + 0x20 : dir - 0x20);
			}
		} else {
			dir = c.heading;
			if (n == 1) {
				c.catching = false;
			}
		}
		i = left == 0 ? n : uint8_t(i + 1);
	} while (i < n);
	const bool moved = (uint32_t(x16) >> 16) != uint32_t(c.px()) || (uint32_t(y16) >> 16) != uint32_t(c.py()) ||
		f != c.frame || dir != c.dir;
	c.x = x16;
	c.y = y16;
	if (moved) {
		c.frame = f;
		c.dir = dir;
		place(c);
	}
	engine_smoke_fire(c);
	return true;
}

// @fn 0x630C40: the army's grid's byte at the cell at least `v` (only while the army attacks; off the map, no).
bool TownLife::army_mark_at(int x, int y, uint8_t v) const {
	return siege_attacking() && grid_cell(siege_marks_, map_, x, y) &&
		siege_marks_[size_t(y) * size_t(map_.width) + size_t(x)] >= v;
}

// @fn 0x630CC0: `v` added to the army's grid's byte at the cell, while the army attacks (`add`).
// @fn 0x630D40: `v` taken from it.
void TownLife::army_mark(int x, int y, uint8_t v, bool add) {
	if (!siege_attacking() || !grid_cell(siege_marks_, map_, x, y)) {
		return;
	}
	uint8_t& m = siege_marks_[size_t(y) * size_t(map_.width) + size_t(x)];
	m = add ? uint8_t(m | v) : uint8_t(m & uint8_t(0xFF - v));
}

// @fn 0x630760: a cell's distance from the attacked gate's cell ([+0x8], [+0xA]: √((2 · dx)² + dy²), truncated).
uint16_t TownLife::army_gate_distance(int x, int y) const {
	const SiegeArmyMemory& a = army();
	return uint16_t(cell_distance(int(int16_t(a.u16(0x8))), int(int16_t(a.u16(0xA))), x, y));
}

// A siege engine's four cells in the army's grid (`v`: 8 a trebuchet's, 0x10 the ram's; the cell, a step north-west,
// east, north-west again).
void TownLife::engine_marks(int x, int y, uint8_t v, bool add) {
	army_mark(x, y, v, add);
	cell_step(x, y, kNW);
	army_mark(x, y, v, add);
	cell_step(x, y, 0x40);
	army_mark(x, y, v, add);
	cell_step(x, y, kNW);
	army_mark(x, y, v, add);
}

// @fn 0x565E10: a trebuchet's (and the ram's, 0x575560's end) way from the pixel (px, py) to its goal (goal_x, goal_y):
// always a diagonal (north-west,
// south-west, north-east or south-east by the goal's side, its pixels compared unsigned), its step a millisecond
// (16.16) ± 2896 · its look's speed / 625 across and ± 31 856 · speed · 0xC56106EB >> 45 down (11 / 17 of it).
void TownLife::engine_way(Creature& c, int px, int py) {
	const uint32_t s = c.look ? c.look->speed : 0;
	const int32_t sy = int32_t((uint64_t(uint32_t(31856u * s)) * 0xC56106EBull) >> 45);
	const int32_t sx = int32_t((uint64_t(uint32_t(2896u * s)) * 0xD1B71759ull) >> 41);
	const bool west = c.goal_x < uint16_t(px);
	const bool north = c.goal_y < uint16_t(py);
	c.heading = west ? (north ? kNW : kSW) : (north ? kNE : kSE);
	c.step_y = north ? -sy : sy;
	c.step_x = west ? -sx : sx;
}

// @fn 0x565D70: a trebuchet's goal the middle of its road in's point [+0x3D] and its road out's from the end (the out
// road's count less it less 1, a byte), 11 pixels lower; its way there from (px, py).
// @fn 0x575560: the ram's the same (its point [+0x41], its road [+0x48]), its way in it.
void TownLife::engine_road_way(Creature& c, int px, int py) {
	const size_t road = c.road;
	if (town_.nodes.size() > 2 && road < town_.nodes[1].size() && road < town_.nodes[2].size()) {
		const auto& in = town_.nodes[1][road];
		const auto& out = town_.nodes[2][road];
		const size_t p = c.road_point;
		const size_t q = uint8_t(uint8_t(out.size()) - c.road_point - 1);
		if (p < in.size() && q < out.size()) {
			c.goal_x = uint16_t((in[p][0] + out[q][0]) >> 1);
			c.goal_y = uint16_t((in[p][1] + out[q][1] + 0x16) >> 1);
		}
	}
	engine_way(c, px, py);
}

// @fn 0x5661D0: a cell a trebuchet may stand on: on the map, grass, no object but the editor's nodes and spawners.
bool TownLife::trebuchet_ground(int x, int y) const {
	if (!map_.in(x, y)) {
		return false;
	}
	const int object = map_.object_at(x, y);
	if (object >= 0 && object != 0x30 && object != 0x31) {
		return false;
	}
	return map_.ground_at(x, y) == 0x28;
}

// @fn 0x565F50: a place for a trebuchet two steps aside from the cell (x, y) the way `dir` ([+0x46], [+0x47]), and
// from there (a step more south-east for north-east, south for south-east and south-west, south-west for north-west) a
// block free in the army's grid and of grass to stand on (0x5661D0): 4 columns north-east by 3 rows north-west when
// `dir` has 0x40, else 3 by 4.
bool TownLife::trebuchet_place(Creature& c, int x, int y, uint8_t dir) {
	cell_step(x, y, dir);
	cell_step(x, y, dir);
	c.stand_x = uint8_t(x);
	c.stand_y = uint8_t(y);
	switch (dir) {  // (0x566104's table by dir − 0x20.)
	case 0x20: cell_step(x, y, kSE); break;
	case 0x60: case 0xA0: cell_step(x, y, kS); break;
	case 0xE0: cell_step(x, y, kSW); break;
	default: break;
	}
	const int rows = (dir & 0x40) ? 3 : 4;
	const int cols = (dir & 0x40) ? 4 : 3;
	for (int j = 0; j < cols; ++j) {
		int cx = x;
		int cy = y;
		for (int i = 0; i < rows; ++i) {
			if (army_mark_at(cx, cy, 1) || !trebuchet_ground(cx, cy)) {
				return false;
			}
			cell_step(cx, cy, kNW);
		}
		cell_step(x, y, kNE);
	}
	return true;
}

namespace {

// 0x5663D0, 0x5669D0: a building's or the gate's pixel's difference to a trebuchet's view: the side nearer it (17
// pixels in and up when more across than down, else 22 up when more than 11 below).
void engine_side(int32_t& dx, int32_t& dy) {
	if (std::abs(dx) > std::abs(dy)) {
		if (dx < 0) {
			dx += 0x11;
		} else if (dx > 0) {
			dx -= 0x11;
		}
		dy -= 0x11;
	} else if (dy > 0xB) {
		dy -= 0x16;
	}
}

}  // namespace

// @fn 0x5669D0: how near (√ of the view's distance², truncated) the nearest of a trebuchet's aims is from the pixel (px,
// py): none (0x7FFFFFFF) if the cell there, the one two rows up or the two above it have an object or are off the map;
// with groups to come their building's side (engine_side), else the nearest of the town's shooters, else of its
// swordsmen (hit or not: 0x5663D0 skips the hit); none of them, √0x7FFFFFFF.
uint32_t TownLife::trebuchet_reach(const Creature& c, int px, int py) {
	(void)c;
	const SiegeArmyMemory& a = army();
	const TownCell2 cell = life_pixel_cell(px & 0xFFFF, py & 0xFFFF);
	auto blocked = [&](int x, int y) { return !map_.in(x, y) || map_.object_at(x, y) >= 0; };
	int x = cell[0];
	int y = cell[1];
	if (blocked(x, y) || blocked(x, y - 2)) {
		return 0x7FFFFFFF;
	}
	if ((y & 1) == 0) {
		--x;
	}
	--y;
	if (blocked(x, y) || blocked(x + 1, y)) {
		return 0x7FFFFFFF;
	}
	int32_t best = 0x7FFFFFFF;
	if (a.u16(0x242) > 0 && a.u8(0x6C) < siege_w_.targets.size()) {
		const SiegeWorld::Target& t = siege_w_.targets[a.u8(0x6C)];
		const TownCell2 p = life_cell_pixel(t.x, t.y);
		int32_t dx = p[0] - (px & 0xFFFF);
		int32_t dy = p[1] - (py & 0xFFFF);
		engine_side(dx, dy);
		const int32_t e = rows_to_cols(dy);
		const int32_t d = e * e + dx * dx;
		if (d < 0x7FFFFFFF) {
			best = d;
		}
	}
	static const uint32_t kLists[4] = {0x14, 0x410, 0x80C, 0xC08};
	auto nearest = [&](uint32_t k) {
		const uint16_t n = siege_view_.u16(0x1004 + 2 * k);
		for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
			const Creature* o = creature(uint16_t(siege_view_.u32(kLists[k] + 4 * uint32_t(i))));
			if (!o) {
				continue;
			}
			const int32_t dx = o->px() - (px & 0xFFFF);
			const int32_t e = rows_to_cols(o->py() - (py & 0xFFFF));
			const int32_t d = e * e + dx * dx;
			if (d < best) {
				best = d;
			}
		}
	};
	if (best == 0x7FFFFFFF) {
		for (uint32_t k = 1; k < 4; ++k) {
			nearest(k);
		}
		if (best == 0x7FFFFFFF) {
			nearest(0);
		}
	}
	return uint32_t(root(best));
}

// @fn 0x5663D0: a trebuchet's aim: with groups to come their building's side; else the nearest of the town's shooters on the
// walls not hit (the view's distance², y · 17 / 11), else with the army through the walls of its swordsmen; else the
// gate's side (through the walls: none). Facing it (by 22.5°: a quarter's way within it, else the diagonal) it shoots
// (0xF; [+0x58] its aim, [+0x5C] 0x80 + its kind: 0 a swordsman, 1..3 a shooter, 4 a building or the gate; [+0x66],
// [+0x68] its pixel); with none, its way to its goal again and walking (2). Its first frame.
uint8_t TownLife::trebuchet_aim(Creature& c) {
	const SiegeArmyMemory& a = army();
	const int px = c.px();
	const int py = c.py();
	int32_t best = 0x7FFFFFFF;
	uint16_t target = 0;
	uint8_t kind = 0;
	int32_t dx = 0;
	int32_t dy = 0;
	auto side_aim = [&](int tx, int ty) {
		int32_t ex = tx - px;
		int32_t ey = ty - py;
		engine_side(ex, ey);
		const int32_t e = rows_to_cols(ey);
		const int32_t d = e * e + ex * ex;
		if (d >= 0x7FFFFFFF) {
			return false;
		}
		best = d;
		target = c.id;
		kind = 4;
		c.aim_x = int16_t(tx);
		c.aim_y = int16_t(ty);
		dx = ex;
		dy = e;
		return true;
	};
	bool aimed = false;
	if (a.u16(0x242) > 0 && a.u8(0x6C) < siege_w_.targets.size()) {
		const SiegeWorld::Target& t = siege_w_.targets[a.u8(0x6C)];
		const TownCell2 p = life_cell_pixel(t.x, t.y);
		aimed = side_aim(p[0], p[1]);
	}
	if (!aimed) {
		static const uint32_t kLists[4] = {0x14, 0x410, 0x80C, 0xC08};
		auto nearest = [&](uint32_t k) {
			const uint16_t n = siege_view_.u16(0x1004 + 2 * k);
			for (uint16_t i = 0; i < n && i < 0xFF; ++i) {
				const Creature* o = creature(uint16_t(siege_view_.u32(kLists[k] + 4 * uint32_t(i))));
				if (!o || o->dying) {
					continue;
				}
				const int32_t ex = o->px() - px;
				const int32_t e = rows_to_cols(o->py() - py);
				const int32_t d = e * e + ex * ex;
				if (d < best) {
					best = d;
					target = o->id;
					kind = uint8_t(k);
					c.aim_x = int16_t(o->px());
					c.aim_y = int16_t(o->py());
				}
			}
		};
		for (uint32_t k = 1; k < 4; ++k) {
			nearest(k);
		}
		if (best == 0x7FFFFFFF && a.u8(0x78) != 0) {
			nearest(0);
		}
		if (best != 0x7FFFFFFF) {
			if (const Creature* o = creature(target)) {
				dx = o->px() - px;
				dy = rows_to_cols(o->py() - py);
			}
		} else {
			const TownCell2 g = life_cell_pixel(a.u16(0x8), a.u16(0xA));
			if (a.u8(0x78) != 0 || !side_aim(g[0], g[1])) {
				dx = g[0] - px;  // (0x566839: through the walls, unconverted, and no aim.)
				dy = g[1] - py;
			}
		}
	}
	const int32_t ax = std::abs(dx);
	const int32_t ay = std::abs(dy);
	uint8_t dir;
	if (414 * ax > 1000 * ay) {
		dir = dx > 0 ? 0x40 : 0xC0;
	} else if (414 * ay > 1000 * ax) {
		dir = dy > 0 ? 0x80 : 0x00;
	} else if (dy > 0) {
		dir = dx > 0 ? kSE : kSW;
	} else {
		dir = dx > 0 ? kNE : kNW;
	}
	if (best == 0x7FFFFFFF) {
		engine_way(c, px, py);
		return anim_start(c, 2);
	}
	c.aim_target = target;
	c.aim_code = uint8_t(kind + 0x80);
	c.heading = dir;
	return anim_start(c, 0x0F);
}

// @fn 0x566E30 (a trebuchet's +0x50), at each new frame of a trebuchet: at its look's first parameter + 1 it holds the frame before for
// its second parameter's frames (then its creak, 0xEE66: the sound's); at the frame 0x11 it throws a stone (a
// projectile of the kind 3 from its place, 0x60 high) at its aim's cell, to the ground (4) at a swordsman and at the
// gate, to the walls (0x3E) at a shooter and at the group's building.
// @fn 0x564660: the trebuchet's looks' two parameters (*0x6E173C its shot's frame, *0x6E1740 its hold: the LCR
// parser's `params`).
uint8_t TownLife::trebuchet_frame(Creature& c, uint8_t f) {
	const auto& p = c.look->params;
	if (p.size() >= 2 && uint32_t(f) == (p[0] & 0xFF) + 1) {
		if (c.hold == 0) {
			c.hold = uint8_t(p[1]);
			return uint8_t(f - 1);
		}
		--c.hold;
		if (c.hold != 0) {
			return uint8_t(f - 1);
		}
		sound(0xEE66, c.px(), c.py());  // 0x566E88: its creak.
	}
	if (f == 0x11) {
		const TownCell2 aim = life_pixel_cell(c.aim_x, c.aim_y);
		uint32_t number = ((uint32_t(aim[0]) << 8) + uint32_t(aim[1])) << 16;
		switch (int(c.aim_code) - 0x80) {
		case 0: number += 0x6004; break;
		case 1: case 2: case 3: number += 0x603E; break;
		case 4: number += army().u16(0x242) == 0 ? 0x6004 : 0x603E; break;
		default: break;
		}
		projectile_make(c.x, c.y, number, 3);
	}
	return f;
}

// @fn 0x566260 (a trebuchet's animation's +0x8, at a sequence's end): a shot's end, with the army attacking and neither collecting
// nor retreating, aiming again (0x5663D0), or walking on to its goal while not standing at its place and more than 15
// from the gate; else (the army gone, collecting or retreating) walking back (its phase + 3: back along its road from
// the point before, or back to where it left it; its step's time begun again). A walk's round on its road in, within
// 15 of the gate, aiming.
void TownLife::trebuchet_sequence_end(Creature& c) {
	const SiegeArmyMemory& a = army();
	const int px = c.px();
	const int py = c.py();
	if (c.seq == 0x0F) {
		if (siege_on() && a.u16(0x3A) == 0 && a.u16(0x3C) == 0) {
			const TownCell2 cell = life_pixel_cell(px, py);
			if (c.phase != 2 && army_gate_distance(cell[0], cell[1]) > 0xF) {
				c.next_seq = 2;
				engine_way(c, px, py);
			} else {
				c.next_seq = 0x0F;
				trebuchet_aim(c);
			}
		} else {
			c.next_seq = 2;
			if (c.phase < 3) {
				c.phase = uint8_t(c.phase + 3);
				if (c.phase == 3) {
					--c.road_point;
					engine_road_way(c, px, py);
				} else {
					if (c.phase == 5) {
						c.phase = 4;
					}
					c.goal_x = c.back_x;
					c.goal_y = c.back_y;
					engine_way(c, px, py);
				}
				c.done = 0;
			}
		}
	}
	if (c.seq == 2 && c.phase == 0) {
		const TownCell2 cell = life_pixel_cell(px, py);
		if (army_gate_distance(cell[0], cell[1]) < 0xF) {
			c.next_seq = 0x0F;
			trebuchet_aim(c);
		}
	}
}

namespace {

// @fn 0x57A4A0 (an effect's +0x48): moved to the pixel (px, py) facing `dir` (the smoke, 0x30, 0x11 and the fire 48 pixels
// lower, 0x81 11), its strips again; nothing when its pixel and facing are those already (its own pixel compared, the
// lowering in it).
bool effect_moved(Creature& e, int px, int py, uint8_t dir) {
	if (e.px() == px && e.py() == py && e.dir == dir) {
		return false;
	}
	e.x = px << 16;
	e.y = py << 16;
	const uint8_t id = e.effect;
	if (id == 0x24 || id == 0x30 || id == 0x11 || id == 0xB0) {
		e.y = int32_t(uint32_t(e.y) + 0x300000u);
	} else if (id == 0x81) {
		e.y = int32_t(uint32_t(e.y) + 0xB0000u);
	}
	e.dir = dir;
	return true;
}

}  // namespace

// @fn 0x564AC0: a trebuchet's step (mode 19). Wrecked ([+0x2C]): five splinters, its explosion (0x23, 11 up; its sound
// 0xEA7E is the sound's), its fire put out, falling (0x91) and lying (0xB1) — then gone, its wreck left fading after 2 s
// (0xC1) and its cells out of the army's grid. Else once a frame (255 times while it catches up its [+0x60], hidden,
// with no time after the first): with the army retreating or collecting, back the way it came (its phase + 3); at its
// goal (either way past it) the next point of its road in, at its place standing (2) and aiming, back along its road
// down to its first point and gone (one off the army's [+0x22E], 0x565A12, given back to the engine), at its
// goal's pixel; its step's time on, its [+0x60] caught up to its step's end; on its road at each step's end, within
// 420 of an aim or 20 of the gate, a place to stand on either side (0x565F50) to go to (phase 1); moving on (walking,
// not standing) its step · the ms. Into a new cell walking: its four cells taken there (in phase 0 not from within 15
// of the gate; the two cells ahead on its diagonal too, but at its goal's cell going back to its road), else back where
// it was with its time, aiming from there when an aim is within 840 (and with the ram there and its time caught up its
// [+0x60] down to its steps' time). Turning a 0x20 to its way at each frame of its animation or while it shoots (at
// once while it catches up). Then its smoke below 2/3 of its life ([+0x2E]: a puff 0x160024 about it, darker the more
// damaged, with the port's wind, every 200 + 1200 · life / 0x10000 ms) and below 1/3 its fire (0x1600B0 + its size 3
// − 9 · life / 0x10000 << 8, made again when its size changes; made at (x, x), a game slip, and moved 22 pixels above it
// the next frame; behind fix_game_bugs() made there).
bool TownLife::trebuchet_step(Creature& c) {
	if (!siege_w_.present) {
		return false;
	}
	const SiegeArmyMemory& a = army();
	int32_t x16 = c.x;
	int32_t y16 = c.y;
	uint8_t dir = c.dir;
	int32_t ms = int32_t(std::min<uint32_t>(raw_elapsed_, 0x1F4));
	bool stepped = false;
	uint8_t f = c.frame;
	if (!(c.phase == 2 && c.seq == 2)) {
		uint8_t counter = 0;
		f = anim_step(c, &counter);
		stepped = counter != 0;
	}
	if (f != c.frame) {
		f = trebuchet_frame(c, f);
	}
	if (c.state != 0) {
		if (c.seq == 0xB1) {
			siege_fade(siege_effect(0xC1, c.x, c.y, c.dir), 2000, -0x80);
			engine_marks(c.cell_x, c.cell_y, 8, false);
			return false;
		}
		if (c.seq != 0x91) {
			for (int k = 0; k < 5; ++k) {
				splinter_make(c.x, c.y, uint8_t(rand()));
			}
			sound(0xEA7E, c.px(), c.py());  // 0x564C10: its wreck's.
			if (c.fire != 0) {
				doomed_.push_back(c.fire);
				c.fire = 0;
			}
			siege_effect(0xB0023, c.x, c.y, kNE);
			f = anim_start(c, 0x91);
		}
		if (f != c.frame) {
			c.frame = f;
			place(c);
		}
		return true;
	}
	const uint8_t n = c.until != 0 ? 0xFF : 1;
	if (c.until != 0) {
		c.catching = true;
	}
	auto catch_up = [&]() {
		// 0x564F79 / 0x56502F: its [+0x60] taken up to its step's end (half the step's rest at a step's start).
		if (c.done < c.total && c.until > 0) {
			if (c.until + c.done > c.total) {
				if (c.done == 0) {
					const int32_t half = int32_t(uint32_t(int32_t(c.total) - ms) >> 1);
					c.until = uint32_t(int32_t(c.until) - half);
					ms += half;
					c.done = uint16_t(c.done + ms);
				} else {
					c.until = c.until - c.total + c.done;
					ms += int32_t(c.total) - int32_t(c.done);
					c.done = c.total;
				}
			} else {
				ms += int32_t(c.until);
				c.done = uint16_t(c.done + c.until);
				c.until = 0;
			}
		}
	};
	TownCell2 cell{};
	uint8_t i = 0;
	do {
		if (i != 0) {
			ms = 0;
		}
		const int32_t prev_x16 = x16;
		const int32_t prev_y16 = y16;
		const int px = int(uint32_t(x16) >> 16);
		const int py = int(uint32_t(y16) >> 16);
		cell = life_pixel_cell(px, py);
		if (c.phase < 3 && (a.u16(0x3A) > 0 || a.u16(0x3C) > 0) && c.until == 0) {
			c.next_seq = 2;
			c.phase = uint8_t(c.phase + 3);
			if (c.phase == 3) {
				--c.road_point;
				engine_road_way(c, px, py);
			} else {
				if (c.phase == 5) {
					c.phase = 4;
				}
				c.goal_x = c.back_x;
				c.goal_y = c.back_y;
				engine_way(c, px, py);
			}
			if (c.done > 0) {
				c.done = uint16_t(c.total - c.done);
			}
		}
		const bool x_there = (c.step_x > 0 && px >= c.goal_x) || (c.step_x < 0 && px <= c.goal_x);
		const bool y_there = (c.step_y > 0 && py >= c.goal_y) || (c.step_y < 0 && py <= c.goal_y);
		if (x_there || y_there) {
			// 0x564EC4: at its goal.
			switch (c.phase) {
			case 0: {
				const size_t in_count = town_.nodes.size() > 1 && c.road < town_.nodes[1].size()
					? town_.nodes[1][c.road].size()
					: 0;
				if (uint32_t(c.road_point) != uint32_t(in_count - 1)) {
					++c.road_point;
				}
				break;
			}
			case 1:
			case 2:
				if (c.phase == 1) {
					c.phase = 2;
					c.until = 0;
				}
				if (a.u16(0x3A) == 0 && a.u16(0x3C) == 0 && c.seq != 0x0F) {
					f = trebuchet_aim(c);
				}
				break;
			case 3:
			case 4:
				c.phase = 3;
				if (c.road_point == 0) {
					// 0x565983: gone off the map (its cells out of the grid, one off the army's [+0x22E] while any,
					// 0x565A12: given back to the engine, take_siege_writes; its fire out).
					engine_marks(c.cell_x, c.cell_y, 8, false);
					if (siege_w_.army.u16(0x22E) != 0) {
						--siege_w_.army.u16(0x22E);
						++siege_writes_.trebuchets_off;
					}
					if (c.fire != 0) {
						doomed_.push_back(c.fire);
						c.fire = 0;
					}
					return false;
				}
				--c.road_point;
				break;
			default:
				break;
			}
			c.done = uint16_t(c.done + ms);
			x16 = int32_t(uint32_t(c.goal_x) << 16);
			y16 = int32_t(uint32_t(c.goal_y) << 16);
			catch_up();
			if (c.done >= c.total) {
				ms += int32_t(c.total) - int32_t(c.done);
				c.done = 0;
			}
			if (c.phase != 2) {
				engine_road_way(c, c.goal_x, c.goal_y);
			}
		} else {
			// 0x56501E: on its way.
			c.done = uint16_t(c.done + ms);
			catch_up();
			if (c.done >= c.total) {
				ms += int32_t(c.total) - int32_t(c.done);
				c.done = 0;
				if (c.phase == 0 &&
					(trebuchet_reach(c, px, py) <= 0x1A4 || army_gate_distance(cell[0], cell[1]) < 0x14) &&
					(trebuchet_place(c, cell[0], cell[1], uint8_t(c.heading + 0x40)) ||
						trebuchet_place(c, cell[0], cell[1], uint8_t(c.heading - 0x40)))) {
					// 0x56512A: to its place, from the middle of the cell it gets to this ms.
					const int gx = int(uint32_t(c.step_x * ms + x16) >> 16);
					const int gy = int(uint32_t(c.step_y * ms + y16) >> 16);
					c.phase = 1;
					const TownCell2 at = life_pixel_cell(gx & 0xFFFF, gy & 0xFFFF);
					const TownCell2 from = life_cell_pixel(at[0], at[1]);
					c.back_x = uint16_t(from[0]);
					c.back_y = uint16_t(from[1]);
					const TownCell2 to = life_cell_pixel(c.stand_x, c.stand_y);
					c.goal_x = uint16_t(to[0]);
					c.goal_y = uint16_t(to[1]);
					x16 = int32_t(uint32_t(c.back_x) << 16);
					y16 = int32_t(uint32_t(c.back_y) << 16);
					ms = 0;
					engine_way(c, c.back_x, c.back_y);
				}
			}
			if (c.phase != 2 && c.seq == 2) {
				x16 += c.step_x * ms;
				y16 += c.step_y * ms;
			}
		}
		// 0x565236: into a new cell walking.
		cell = life_pixel_cell(int(uint32_t(x16) >> 16), int(uint32_t(y16) >> 16));
		if ((cell[0] != c.cell_x || cell[1] != c.cell_y) && c.seq == 2) {
			bool free = !(c.phase == 0 && army_gate_distance(c.cell_x, c.cell_y) < 0xF);
			engine_marks(c.cell_x, c.cell_y, 8, false);
			int tx = cell[0];
			int ty = cell[1];
			free = free && !army_mark_at(tx, ty, 1);
			cell_step(tx, ty, kNW);
			free = free && !army_mark_at(tx, ty, 1);
			cell_step(tx, ty, 0x40);
			free = free && !army_mark_at(tx, ty, 1);
			cell_step(tx, ty, kNW);
			free = free && !army_mark_at(tx, ty, 1);
			const TownCell2 goal = life_pixel_cell(c.goal_x, c.goal_y);
			bool take;
			if (cell == goal) {
				take = c.phase == 4 || free;
			} else {
				// The two cells ahead on its diagonal (from the new cell's fourth, or from the new cell).
				int ex = tx;
				int ey = ty;
				uint8_t s1 = 0;
				uint8_t s2 = 0;
				switch (c.heading) {
				case 0x20: s1 = 0x40; s2 = kNW; break;
				case 0x60: ex = cell[0]; ey = cell[1]; s1 = 0x40; s2 = kSW; break;
				case 0xA0: ex = cell[0]; ey = cell[1]; s1 = 0xC0; s2 = kSE; break;
				case 0xE0: s1 = 0xC0; s2 = kNE; break;
				default: break;
				}
				if (s1 != 0) {
					cell_step(ex, ey, s1);
					free = free && !army_mark_at(ex, ey, 1);
					cell_step(ex, ey, s2);
					free = free && !army_mark_at(ex, ey, 1);
				}
				take = free;
			}
			if (take) {
				c.cell_x = uint16_t(cell[0]);
				c.cell_y = uint16_t(cell[1]);
			} else {
				// 0x56560E: back where it was, its time with it.
				cell = {c.cell_x, c.cell_y};
				const uint16_t was = c.done;
				c.done = uint16_t(was - uint16_t(ms));
				if (uint32_t(ms) >= uint32_t(was)) {
					c.done = uint16_t(c.done + c.total);
				}
				x16 = prev_x16;
				y16 = prev_y16;
				const uint32_t d = trebuchet_reach(c, px, py);
				if (a.u16(0x3A) == 0 && a.u16(0x3C) == 0 && d <= 0x348 && d > 0 && c.until == 0) {
					f = trebuchet_aim(c);
				} else {
					f = c.frame;
				}
				const Creature* ram = creature(uint16_t(scene_.u32(0x574)));
				if (!ram || ram->until == 0) {
					const uint32_t most = uint32_t(c.total) * n;
					if (c.until > most) {
						c.until = most;
					}
				}
			}
			engine_marks(cell[0], cell[1], 8, true);
		}
		// 0x565779: its turn.
		const uint32_t left = c.until;
		if (c.until == 0 && !c.catching) {
			if ((stepped || c.seq == 0x0F) && c.heading != dir) {
				dir = uint8_t(uint8_t(c.heading - dir) < 0x80 ? dir + 0x20 : dir - 0x20);
			}
		} else {
			dir = c.heading;
			if (n == 1) {
				c.catching = false;
			}
		}
		i = left == 0 ? n : uint8_t(i + 1);
	} while (i < n);
	const bool moved = (uint32_t(x16) >> 16) != uint32_t(c.px()) || (uint32_t(y16) >> 16) != uint32_t(c.py()) ||
		f != c.frame || dir != c.dir;
	c.x = x16;
	c.y = y16;
	if (moved) {
		c.frame = f;
		c.dir = dir;
		place(c);
	}
	engine_smoke_fire(c);
	return true;
}

// @fn 0x630A80 (from the scene built with the army attacking, 0x62D14E): the town's three gates of the army's
// [+0x244 + 4·g] (their records) as creatures (class 0x19, [+0x5FC + 4·g]), none without a gate ([+0x8] 0xFFFF):
// a column out from the record (east for the types 0x34 and 0x37, else west) and two rows up; facing north-west /
// north-east (those types / the others) when that cell is inside the town, else south-east / south-west; at its
// cell's middle 7 up and 5 across (8 and 2 for the ways with 0x40; one more across facing east of south); its number
// the town ([+0x5D3]), 0xFF in its second byte for the attacked gate ([+0x6D]; none made once the army is through,
// [+0x78]), 0xFF in its third with the army near ([+0x42] below 0x200).
void TownLife::siege_gates() {
	const SiegeArmyMemory& a = army();
	if (a.u16(0x8) == 0xFFFF) {
		return;
	}
	uint32_t number = a.u8(0x5D3);
	if (a.u16(0x42) < 0x200) {
		number += 0xFF0000;
	}
	for (uint32_t g = 0; g < 3; ++g) {
		const BuildingRecord* r = siege_w_.record(a.u32(0x244 + 4 * g));
		if (!r) {
			continue;
		}
		const bool turned = r->type == 0x37 || r->type == 0x34;
		const int x = turned ? r->x + 1 : r->x - 1;
		const int y = r->y - 2;
		uint8_t dir;
		if (map_.inside(x, r->y)) {
			dir = turned ? kNW : kNE;
		} else {
			dir = turned ? kSE : kSW;
		}
		if (g == a.u8(0x6D)) {
			if (a.u8(0x78) != 0) {
				continue;
			}
			number |= 0xFF00;
		} else {
			number &= 0xFF00FF;
		}
		const TownCell2 p = life_cell_pixel(x, y);
		const int py = p[1] - ((dir & 0x40) ? 8 : 7);
		int px = p[0] + ((dir & 0x40) ? 2 : 5);
		if (dir < 0x80) {
			++px;
		}
		scene_.u32(0x5FC + 4 * g) = gate_make(number, px, py, dir);
	}
}

// Whether one of the citizens coming in by a road (the view's [+0xC5A0 + 4·group] from [+0xC5B8 + 2·group], [+0xC5C0
// + 2·group] of them) walks the road `road` (its [+0x68]).
bool TownLife::walker_coming(uint8_t road) const {
	for (const Creature& o : creatures_) {
		if (o.group >= 0 && o.group < 4 && o.mode == 1 && o.road == road) {
			return true;
		}
	}
	return false;
}

// A creature's look's frames' time (0x558770's 1000 / fps): a gate's quartered at each gate's break (0x57DE32, its
// look's for ever; behind fix_game_bugs() the breaking gate's own only).
uint32_t TownLife::look_ms(const Creature& c) const {
	const uint32_t fps = c.look ? c.look->fps : 0;
	uint32_t ms = fps ? 1000 / fps : 0;
	if (ms == 0) {
		ms = 1;
	}
	if (c.cls == 0x19) {
		ms >>= fix_game_bugs() ? c.frame_shift : gate_frame_shift_;
	}
	return ms;
}

// @fn 0x57D380 (a gate's +0x40, by 0x590610): the first look of the class; [+0x2D] the town, [+0x2E] the attacked
// gate (the number's second byte); closed (0xCE: its first frame held) with the army near (the number's third byte),
// else closing (0xEE: from its last frame backwards); [+0x2F] the road in (tag 1) with a point within 5 of its cell
// (2 · dx, dy), else 0, and closed at once when no citizen comes in by it; its strips put 11 pixels lower facing north
// (0x20, 0xE0) or higher facing south (0x60, 0xA0) than it is drawn.
uint16_t TownLife::gate_make(uint32_t number, int x, int y, uint8_t dir) {
	const std::vector<const LcrAnim*>& looks = people[0x19];
	if (looks.empty()) {
		return 0;
	}
	Creature c;
	c.cls = 0x19;
	c.mode = 23;
	c.number = number;
	c.id = new_id();
	c.look = looks[0];
	c.look_index = 0;
	c.gate_attacked = (number & 0xFF00) != 0;
	c.x = x << 16;
	c.y = y << 16;
	c.dir = dir;
	c.frame_due = 0;
	c.frame = anim_start(c, (number & 0xFF0000) != 0 ? 0xCE : 0xEE);
	const TownCell2 cell = life_pixel_cell(x, y);
	uint8_t road = 0;
	bool found = false;
	for (size_t r = 0; r < 3 && !found && town_.nodes.size() > 1 && r < town_.nodes[1].size(); ++r) {
		for (const TownCell2& pt : town_.nodes[1][r]) {
			const TownCell2 pc = life_pixel_cell(pt[0], pt[1]);
			const int dx = (cell[0] - pc[0]) * 2;
			const int dy = cell[1] - pc[1];
			if (dy * dy + dx * dx <= 0x19) {
				road = uint8_t(r);
				found = true;
				break;
			}
		}
	}
	c.gate_road = road;
	if (c.seq == 0xEE && !walker_coming(road)) {
		c.frame = anim_start(c, 0xCE);
	}
	c.strip_dy = dir == 0x20 || dir == 0xE0 ? 11 : dir == 0x60 || dir == 0xA0 ? -11 : 0;
	place(c);
	made_.push_back(std::move(c));
	return made_.back().id;
}

// 0x57DDA5..: the attacked gate breaking (0x91). With the siege on (0x633AE0), the army not retreating and the gate's
// strength (the army's [+0x0], 0x10000 whole) gone: its break played (its look's frames' time quartered once: its
// sound 0xEA7E); still standing (the army not through): the sequence 0x11's first frame, whole, or its next, damaged,
// below half its strength; else (the siege over or the army through) its frames back a frame each frame's time, and
// before the first opening (0x8E).
uint8_t TownLife::gate_breaking(Creature& c) {
	const SiegeArmyMemory& a = army();
	int first = 0;  // (0x5576C0: the sequence 0x11's first frame.)
	for (const LcrSequence& q : c.look->sequences) {
		if (q.id == 0x11) {
			first = q.first;
			break;
		}
	}
	if (siege_on() && a.u16(0x3A) == 0 && a.u32(0x0) == 0) {
		if (!c.gate_broke) {
			c.gate_broke = true;
			sound(0xEA7E, c.px(), c.py());  // 0x57DDF3: its break's.
			if (fix_game_bugs()) {
				c.frame_shift = 2;
			} else {
				gate_frame_shift_ = uint8_t(gate_frame_shift_ + 2);
			}
		}
		return anim_step(c);
	}
	if (siege_on() && a.u16(0x3A) == 0 && a.u8(0x78) == 0) {
		const uint8_t g = uint8_t(first + 1);
		return uint8_t(g - uint8_t((uint32_t(g - first) * a.u32(0x0) + 0x7FFF) >> 16));
	}
	uint8_t g = c.frame;
	if (now_ >= c.frame_due) {
		--g;
		if (g == uint8_t(first - 1)) {
			g = anim_start(c, 0x8E);
		}
		c.frame_due = now_ + look_ms(c);
	}
	return g;
}

// @fn 0x57DC40: a gate's step (mode 23), by its sequence: closing (0xEE) held while the army attacks still far ([+0x42]
// 0x200 or more) and a citizen comes in by its road; opening (0x8E) played, then (0xAE) gone; closed (0xCE): with the
// siege on and the army not retreating, the attacked gate breaking (0x91, gate_breaking), the others held; else
// opening; broken (0xB1) gone. Its strips again at a new frame.
// @skip 0x57D880: a gate's move (+0x48): no siege code moves a gate.
bool TownLife::gate_step(Creature& c) {
	const SiegeArmyMemory& a = army();
	uint8_t f = c.frame;
	switch (c.seq) {
	case 0x8E:
		f = anim_step(c);
		break;
	case 0x91:
		f = gate_breaking(c);
		break;
	case 0xAE:
	case 0xB1:
		return false;
	case 0xCE:
		if (siege_on() && a.u16(0x3A) == 0) {
			if (!c.gate_attacked) {
				f = c.frame;
				break;
			}
			anim_start(c, 0x91);
			c.gate_broke = false;
			f = gate_breaking(c);
			break;
		}
		f = anim_start(c, 0x8E);
		break;
	case 0xEE:
		if (siege_attacking() && a.u16(0x42) >= 0x200 && walker_coming(c.gate_road)) {
			f = c.frame;
		} else {
			f = anim_step(c);
		}
		break;
	default:
		break;
	}
	if (f == 0xFF) {
		return false;
	}
	if (f != c.frame) {
		c.frame = f;
		place(c);
	}
	return true;
}

// A siege engine's smoke and fire (the trebuchet's 0x565881.., the ram's 0x575097..): below 2/3 of its life ([+0x2E]) a
// puff (0x160024) about it, darker the more damaged, with the port's wind, every 200 + 1200 · life / 0x10000 ms of the
// view's clock; below 1/3 its fire (0x1600B0 + its size 3 − 9 · life / 0x10000 << 8), made again when its size
// changes, moved 22 pixels above it each frame (made at (x, x), a game slip: behind fix_game_bugs() made there).
void TownLife::engine_smoke_fire(Creature& c) {
	const uint32_t life = c.ammo;
	if (life * 3 < 0x20000) {
		const uint32_t wait = ((life * 1200) >> 16) + 200;
		if (now_ > c.smoke_due) {
			const int ry = rand() % 0xCF0 - 0x678;
			const int rx = rand() % 0x1400 - 0xA00;
			const uint16_t id = siege_effect(0x160024, int32_t(uint32_t(c.x) + (uint32_t(rx) << 8)),
				int32_t(uint32_t(c.y) + (uint32_t(ry) << 8)), kNE);
			c.smoke_due = now_ + wait;
			if (Creature* s = creature(id)) {
				const int32_t w = wind_strength_;
				s->alpha = uint8_t(((life * 345) >> 16) + 0x19);
				s->move_x = (battle_math::sine(wind_dir_) * w + 500) / 1000;
				s->move_y = (500 - battle_math::cosine(wind_dir_) * w) / 1000;
			}
		} else if (now_ + wait < c.smoke_due) {
			c.smoke_due = now_ + wait;
		}
	}
	if (life * 3 < 0x10000) {
		const uint8_t level = uint8_t(3 - ((life * 9) >> 16));
		if (c.fire != 0) {
			Creature* e = creature(c.fire);
			if (e && e->look && e->look->variant == level) {
				if (effect_moved(*e, c.px(), c.py() - 0x16, 0)) {
					place(*e);
				}
			} else {
				doomed_.push_back(c.fire);
				c.fire = 0;
			}
		}
		if (c.fire == 0) {
			const uint32_t number = 0x1600B0 + (uint32_t(level) << 8);
			c.fire = fix_game_bugs() ? siege_effect(number, c.px() << 16, (c.py() - 0x16) << 16, 0)
									 : siege_effect(number, c.x, c.x, kNE);
		}
	} else if (c.fire != 0) {
		doomed_.push_back(c.fire);
		c.fire = 0;
	}
}

// @fn 0x57B640 (class 0x13 by 0x590610 with the number 0): a splinter thrown from the pixel (x16, y16) the way `dir`: a look
// at random (the view's animations on), its arc's height its look's first parameter + rand() % its second, its way's
// length its third + rand() % its fourth (bytes), its sequence 0.
// @fn 0x57BD30: the splinters' looks' four parameters (*0x6E2E88: the LCR parser's `params`).
void TownLife::splinter_make(int32_t x16, int32_t y16, uint8_t dir) {
	const std::vector<const LcrAnim*>& looks = people[0x13];
	if (looks.empty()) {
		return;
	}
	Creature c;
	c.cls = 0x13;
	c.mode = 22;
	c.id = new_id();
	c.look = animations() ? looks[size_t(uint32_t(rand()) % looks.size())] : looks[0];  // (0x57B666: else the first.)
	const auto& p = c.look->params;
	const uint32_t r1 = uint32_t(rand());
	c.arc = p.size() >= 2 && p[1] ? uint8_t(r1 % p[1] + p[0]) : 0;
	const uint32_t r2 = uint32_t(rand());
	c.way_length = p.size() >= 4 && p[3] ? uint8_t(r2 % p[3] + p[2]) : 1;
	c.way_done = 0;
	c.x = x16;
	c.y = y16;
	c.dir = dir;
	c.rise = 0;
	c.frame = anim_start(c, 0);
	place(c);
	made_.push_back(std::move(c));
}

// @fn 0x57B8A0: a splinter's flight (mode 22): on by the frame's ms · its look's speed / 10 000 pixels its way (16.16; down
// the screen 11 / 17 of it), not past its way's length; its height on a parabola of its arc's; at its end gone: on water
// (the ground's class 0xE or 0x13) a splash (2), else dust (0x80020), with their sounds (0xEA92, 0xEE98: the sound's).
// (Its pixel's test against x16's low word, a game slip: it moves on; behind fix_game_bugs() its pixel, its place kept.)
bool TownLife::splinter_step(Creature& c) {
	const uint32_t speed = c.look ? c.look->speed : 0;
	const uint32_t d = uint32_t((uint64_t(uint32_t(raw_elapsed_ * speed) << 12) * 0xD1B71759ull) >> 41);
	const int32_t e = int32_t(d) >> 8;
	int32_t x16 = c.x + ((e * battle_math::sine(c.dir)) >> 8);
	const int32_t v = (e * battle_math::cosine(c.dir)) >> 8;
	const int32_t hi = int32_t((int64_t(-22 * v) * 0x78787879LL) >> 32) >> 4;
	int32_t y16 = c.y + hi + (hi < 0 ? 1 : 0);
	const uint32_t end = uint32_t(c.way_length & 0xFF) << 16;
	c.way_done += d;
	if (c.way_done > end) {
		c.way_done = end;
	}
	const uint32_t t = end ? c.way_done / (uint32_t(c.way_length & 0xFF) << 8) : 0;
	int32_t h;
	if (t > 0x80) {
		const int32_t k = int32_t(t) - 0x80;
		h = (int32_t(c.arc) * k * k) >> 14;
	} else {
		const int32_t k = 0x80 - int32_t(t);
		h = (k * k * int32_t(c.arc)) >> 14;
	}
	const uint8_t height = uint8_t(c.arc - uint8_t(h));
	const uint8_t f = anim_step(c);
	if (fix_game_bugs()) {
		if ((x16 >> 16) == c.px() && (y16 >> 16) == c.py() && f == c.frame && height == uint8_t(c.rise) &&
			c.way_done != end) {
			c.x = x16;
			c.y = y16;
			return true;
		}
	} else if ((x16 & 0xFFFF) == c.px() && (y16 & 0xFFFF) == c.py() && f == c.frame && height == uint8_t(c.rise)) {
		return true;
	}
	if (c.way_done == end) {
		const TownCell2 cell = life_pixel_cell(int(uint32_t(x16) >> 16), int(uint32_t(y16) >> 16));
		if (map_.in(cell[0], cell[1])) {
			const uint8_t ground = map_.ground_at(cell[0], cell[1]);
			const bool water = ground == 0x0E || ground == 0x13;
			sound(water ? 0xEA92 : 0xEE98, x16 >> 16, y16 >> 16);  // 0x57BB4x, 0x57BB9x: first.
			siege_effect(water ? 2 : 0x80020, x16, y16, kNE);
		}
		return false;
	}
	c.x = x16;
	c.y = y16;
	c.frame = f;
	c.rise = height;
	place(c);
	return true;
}

}  // namespace p3::data
