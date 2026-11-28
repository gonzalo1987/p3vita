// The ships in sight of the players' ships at sea (ships_in_sight.hpp): 0x50DC50 and 0x50D2B0, as the game's.

#include "p3data/ships_in_sight.hpp"

#include <climits>
#include <cstring>

#include "p3data/town_tick/internal.hpp"

namespace p3::data {

namespace {

constexpr uint32_t kGameControl = 0x6DF2F0;  // The real-time object: [+0x0] & 2 a network game.
constexpr uint32_t kKeepDistance = global::kShips + 0xFC;  // u16: the distance² a kept ship may be at
constexpr uint32_t kSightWidth = global::kShips + 0xFE;  // u16: how far in x and y the ship sees
constexpr uint32_t kStormSlots = global::kShips + 0x20;  // 16 slots of 12 bytes; [+0xA] the sea map's countdown
constexpr uint16_t kNone = 0xFFFF;
constexpr int32_t kEmpty = INT32_MIN;  // A place without a ship (0x80000000).
constexpr int32_t kKept = INT32_MAX;   // A place with a ship kept or that flees (0x7FFFFFFF).

// 0x50D2B0's two tables on its stack, by the heading (0..15; Sailing masks it): a step's x, then its y.
constexpr int8_t kStep[32] = {-9, -10, -9, -7, -4, 0, 4, 7, 9, 10, 9, 7, 4, 0, -4, -7,
	4, 0, -4, -7, -9, -10, -9, -7, -4, 0, 4, 7, 9, 10, 9, 7};

// dx² + dy², in 32 bits as the game's imul.
int32_t square_sum(int32_t dx, int32_t dy) {
	return int32_t(uint32_t(dx) * uint32_t(dx) + uint32_t(dy) * uint32_t(dy));
}

}  // namespace

void fn_50d2b0(SaveGame& save, uint16_t index, bool tell) {
	GlobalMemory& g = save.globals;
	// With the flag, after 0x46F340 (the interface's): 0x459790 with 2 on the sea map, the alarm of the ship `i` at
	// its point; it takes one rand() of the world first, whatever it does next (SaveGame::sea_alarm, for the viewer's
	// sound).
	auto alarm = [&](uint32_t i, const ShipMemory& b) {
		if (tell) {
			save.sea_alarm(i, b.s16(0x1E), b.s16(0x22), int(tick::game_rand(save)));
		}
	};
	const uint32_t count = g.u16(global::kShipCount);
	if (index >= save.ships.size()) {
		return;
	}
	ShipMemory& a = save.ships[index].memory;
	auto ship = [&](uint32_t i) -> ShipMemory& { return save.ships[i].memory; };
	// The two places kept (0x50D371..0x50D435).
	int32_t score[2];
	for (int k = 0; k < 2; ++k) {
		uint16_t& place = a.u16(0x50 + 2 * size_t(k));
		score[k] = kEmpty;
		if (place >= count || place >= save.ships.size()) {
			continue;
		}
		const ShipMemory& b = ship(place);
		const uint16_t state = b.u16(0x134);
		if (state == 0x12 && b.u16(0x138) > 0) {
			save.sea_lost_from_sight(place);  // 0x50D3B1: the sea map told (0x452F60).
			place = kNone;
			continue;
		}
		if (state != 0xF && state != 0x12) {
			place = kNone;
			continue;
		}
		const int32_t dx = int32_t(b.s16(0x1E)) - a.s16(0x1E);
		const int32_t dy = int32_t(b.s16(0x22)) - a.s16(0x22);
		if ((b.u16(0xA) < count || b.u16(0xC) < count) && int32_t(g.u16(kKeepDistance)) >= square_sum(dx, dy)) {
			score[k] = kKept;
			continue;
		}
		save.sea_lost_from_sight(place);  // 0x50D413: the sea map told (0x452F60).
		place = kNone;
	}
	if (score[0] < score[1]) {
		// The first empty, the second kept: it moves up (0x50D447).
		score[0] = score[1];
		a.u16(0x50) = a.u16(0x52);
		a.u16(0x52) = kNone;
		score[1] = kEmpty;
	} else if (score[1] == kKept) {
		return;  // Both kept (0x50D475).
	}
	// The list by x around the ship (0x50D481..0x50D927).
	const uint8_t heading = a.u8(0x1) & 0xF;
	const int32_t step_x = kStep[heading];
	const int32_t step_y = kStep[16 + heading];
	const int32_t width = g.u16(kSightWidth);
	const int32_t ax = a.s16(0x1E);
	const int32_t ay = a.s16(0x22);
	auto look = [&](uint32_t i, const ShipMemory& b, bool smaller) {
		if (b.u8(0x0) == a.u8(0x0)) {
			return;
		}
		const int32_t by = b.s16(0x22);
		if (by < ay - width || by > ay + width) {
			return;
		}
		const uint16_t state = b.u16(0x134);
		if (state == 0x15) {
			// A storm: its slot's countdown for the sea map (and 0x46F340 with the slot's x and y, 0x459790 with the
			// flag: the interface's).
			const uint8_t slot = b.u8(0x39);
			if (slot < 0x10) {
				g.u16(kStormSlots + 0xA + 12 * uint32_t(slot)) = 0xFF;
				alarm(i, b);  // 0x50D5F9, 0x50D82F (by the slot's: not past the 16).
			}
			return;
		}
		if (i == a.u16(0x52) || i == a.u16(0x50)) {
			return;
		}
		if (state == 0x12) {
			// Towards smaller x only one without a wait (0x50D58E); towards larger x, any (0x50D7C4).
			if (smaller && b.u16(0x138) != 0) {
				return;
			}
			if (score[0] < kKept) {
				score[1] = score[0];
				score[0] = kKept;
				a.u16(0x52) = a.u16(0x50);
				a.u16(0x50) = uint16_t(i);
				alarm(i, b);  // 0x50D5F9, 0x50D82F.
			} else if (score[1] < kKept) {
				a.u16(0x52) = uint16_t(i);
				score[1] = kKept;
				alarm(i, b);  // 0x50D652, 0x50D888.
			}
			return;
		}
		if (state != 0xF) {
			return;
		}
		const int32_t dx = int32_t(b.s16(0x1E)) - ax;
		const int32_t dy = by - ay;
		const uint8_t other = b.u8(0x1) & 0xF;
		const int32_t now = square_sum(dx, dy);
		const int32_t later = square_sum(dx + (step_x - kStep[other]), dy + (step_y - kStep[16 + other]));
		const int32_t change = int32_t(uint32_t(later) - uint32_t(now));
		if (change <= score[1]) {
			return;
		}
		a.u16(0x52) = uint16_t(i);
		if (change <= score[0]) {
			score[1] = change;
		} else {
			score[1] = score[0];
			score[0] = change;
		}
	};
	for (uint32_t i = a.u16(0xA); i < count && i < save.ships.size(); i = ship(i).u16(0xA)) {
		const ShipMemory& b = ship(i);
		if (b.s16(0x1E) < ax - width) {
			break;
		}
		look(i, b, true);
	}
	for (uint32_t i = a.u16(0xC); i < count && i < save.ships.size(); i = ship(i).u16(0xC)) {
		const ShipMemory& b = ship(i);
		if (b.s16(0x1E) > ax + width) {
			break;
		}
		look(i, b, false);
	}
	// A pirate's ([+0x15C]): 0x46F340 for its two ships and with the flag their alarm (0x50D991). A storm in a place is
	// forgotten (0x50D99C).
	if (a.u8(0x15C) != 0) {
		for (size_t o : {size_t(0x50), size_t(0x52)}) {
			const uint16_t place = a.u16(o);
			if (place < count && place < save.ships.size()) {
				alarm(place, ship(place));
			}
		}
	}
	for (size_t o : {size_t(0x50), size_t(0x52)}) {
		const uint16_t place = a.u16(o);
		if (place < count && place < save.ships.size() && ship(place).u16(0x134) == 0x15) {
			a.u16(o) = kNone;
		}
	}
}

void fn_50dc50(SaveGame& save) {
	const GlobalMemory& g = save.globals;
	const uint32_t merchants = g.u16(global::kWorldMerchantCount);
	const uint32_t player = g.u32(global::kPlayer);
	uint32_t first = 0;
	uint32_t end = merchants;
	if ((g.u8(kGameControl) & 2) == 0) {
		if (player >= merchants) {
			return;
		}
		first = player;
		end = player + 1;
	}
	const uint32_t count = g.u16(global::kShipCount);
	const uint32_t convoys = save.convoy_count();
	for (uint32_t m = first; m < end && m < save.merchants.size(); ++m) {
		const MerchantMemory& merchant = save.merchants[m].memory;
		if (merchant.u16(0x8) != 0) {
			continue;  // The computer's.
		}
		const bool tell = m == player && merchant.u8(0x3B) != 0;
		for (uint32_t s = merchant.u16(0xE); s < count && s < save.ships.size(); s = save.ships[s].memory.u16(0x4)) {
			ShipMemory& ship = save.ships[s].memory;
			const uint16_t convoy = ship.u16(0x8);
			bool forget = false;
			if (convoy >= convoys || convoy >= save.convoys.size()) {
				if (ship.u16(0x134) == 0xF) {
					fn_50d2b0(save, uint16_t(s), tell);
				} else {
					forget = true;
				}
			} else {
				const uint16_t guide = save.convoys[convoy].u16(0x10);
				if (s == guide) {
					if (ship.u16(0x134) == 0xF) {
						fn_50d2b0(save, uint16_t(s), tell);
					} else {
						forget = true;
					}
				} else if (save.convoys[convoy].u8(0x0) != ship.u8(0x0) && guide < save.ships.size()) {
					fn_50d2b0(save, guide, tell);
					std::memcpy(&ship.u16(0x50), &save.ships[guide].memory.u16(0x50), 4);
				} else {
					forget = true;
				}
			}
			if (forget) {
				ship.u16(0x50) = kNone;
				ship.u16(0x52) = kNone;
			}
		}
	}
}

}  // namespace p3::data
