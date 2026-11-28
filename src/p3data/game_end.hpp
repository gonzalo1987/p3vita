#pragma once

// The game's end (roadmap section 1): the merchants' ranking of the end screen.

#include <cstdint>
#include <vector>

#include "p3data/savegame.hpp"

namespace p3::data {

// A merchant's row of the end screen's ranking: the game's record of 0x24 bytes in the array [+0x348] of the end
// screen (*0x6CBB30), field by field (its pointer to the merchant [+0x20] kept as his index).
struct RankingEntry {
	uint8_t merchant = 0;  // [+0x0] the merchant's index (from 0x14).
	int32_t points = 0;  // [+0x4]
	int32_t reputation = 0;  // [+0x8] 0x4F73D0, widened from its s16.
	int32_t wealth = 0;  // [+0xC] the merchant's [+0x46C].
	uint16_t ships = 0;  // [+0x10] the merchant's [+0x478].
	uint8_t offices = 0;  // [+0x12] his offices.
	int32_t buildings = 0;  // [+0x14] their [+0x2D2] + [+0x2D4].
	int32_t employees = 0;  // [+0x18] their [+0x448].
	bool ai = false;  // [+0x1C] [+0x8] not 0 and without the bit 15.
	bool shown = false;  // [+0x1D] in the table.
};

// 0x4220D0 (on the end screen *0x6CBB30, with `sort_all` its argument and `with_reputation` its byte [+0x34C]): one
// row per merchant from 0x14, in their order, then sorted by points. With `sort_all` (no call in the game) all of them
// from the most points down; without it, the humans and, while there are fewer than 8 shown, the AI's with the most
// points are shown, and the 8 shown with the most points go first, the rest staying where the swaps left them.
std::vector<RankingEntry> fn_4220d0(const SaveGame& save, bool sort_all, bool with_reputation);

// 0x4220B0 (on *0x6CBB30): the ranking without `sort_all` and its first merchant, the game's winner (the end of the
// game, the event 0x0E). `with_reputation`: the end screen's byte [+0x34C], which only the end screen sets (0x421F30,
// whether someone achieved the goal); before the first end screen, a byte the game never set (a game bug: here 0).
uint16_t fn_4220b0(const SaveGame& save, bool with_reputation);

}  // namespace p3::data
