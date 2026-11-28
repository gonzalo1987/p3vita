#include "p3data/game_end.hpp"

#include <cmath>
#include <utility>

#include "p3data/game_memory.hpp"

namespace p3::data {

namespace tick::events_detail {
// town_tick/events.cpp: the merchant's reputation in all the towns.
int16_t fn_4f73d0(const SaveGame& save, int merchant);
}  // namespace tick::events_detail
namespace tick::merchants_detail {
// town_tick/merchants.cpp: the merchant's title in the notices.
uint8_t fn_4f9430(const SaveGame& save, int merchant);
}  // namespace tick::merchants_detail

namespace {

constexpr uint32_t kOfficeCount = global::kWorldOfficeCount;  // u16
constexpr uint32_t kMerchantCount = global::kWorldMerchantCount;  // u16
constexpr int kShownRows = 8;  // The end screen's table (0x4223AE, 0x42249F: 0x120 bytes of records).

// One row as 0x4220D0's loop fills it (0x422138..0x422396), but for its points' order.
RankingEntry ranking_entry(const SaveGame& save, uint32_t merchant, bool with_reputation) {
	const MerchantMemory& m = save.merchants[merchant].memory;
	RankingEntry r;
	r.merchant = uint8_t(merchant);
	const uint16_t kind = m.u16(0x8);
	r.ai = kind != 0 && (kind & 0x8000) == 0;
	r.wealth = m.s32(0x46C);
	r.ships = m.u16(0x478);
	// His offices, by their list ([+0xC], each one's [+0x2C8]).
	uint32_t offices = 0;
	int32_t buildings = 0;
	int32_t employees = 0;
	for (uint32_t i = m.u16(0xC); i < save.globals.u16(kOfficeCount); i = save.offices[i].memory.u16(0x2C8)) {
		const OfficeMemory& o = save.offices[i].memory;
		buildings += int32_t(o.u16(0x2D2)) + int32_t(o.u16(0x2D4));
		employees += int32_t(o.u16(0x448));
		++offices;
	}
	r.offices = uint8_t(offices);
	r.buildings = buildings;
	r.employees = employees;
	int32_t title = tick::merchants_detail::fn_4f9430(save, int(merchant));
	if (title > 7) {
		title -= 7;  // The women's titles (8..14) as the men's.
	}
	const int32_t rank = m.u8(0x39C + m.u8(0x19));
	r.reputation = tick::events_detail::fn_4f73d0(save, int(merchant));
	const int32_t standing = title + 2 * rank;
	r.points = (with_reputation ? r.reputation : 0) + 3 * standing + 2 * r.reputation;
	// The wealth's square root, by hundreds (0x63AAE4, then __ftol): a debt takes it away.
	if (r.wealth < 0) {
		r.points -= int32_t(std::sqrt(double(r.wealth / -100)));
	} else {
		r.points += int32_t(std::sqrt(double(r.wealth / 100)));
	}
	if (r.points < 0) {
		r.points = 0;
	}
	r.shown = !r.ai;
	return r;
}

}  // namespace

std::vector<RankingEntry> fn_4220d0(const SaveGame& save, bool sort_all, bool with_reputation) {
	// The merchants from 0x14, counted in a byte (the count's low byte).
	const uint8_t n = uint8_t(uint8_t(save.globals.u16(kMerchantCount)) - 0x14);
	std::vector<RankingEntry> rows;
	rows.reserve(n);
	int humans = 0;
	for (uint32_t i = 0; i < n; ++i) {
		rows.push_back(ranking_entry(save, i + 0x14, with_reputation));
		if (!rows.back().ai) {
			++humans;
		}
	}
	// The row with the most points among `first`..n − 1 that `wanted` accepts (the first of equals), or −1.
	const auto best = [&](int first, auto wanted) {
		int found = -1;
		int32_t most = -1;
		for (int k = first; k < int(n); ++k) {
			if (wanted(rows[size_t(k)]) && rows[size_t(k)].points > most) {
				most = rows[size_t(k)].points;
				found = k;
			}
		}
		return found;
	};
	if (sort_all) {
		// 0x4224BB: every row, the most points first.
		for (int k = 0; k < int(n); ++k) {
			std::swap(rows[size_t(k)], rows[size_t(best(k, [](const RankingEntry&) { return true; }))]);
		}
		return rows;
	}
	// 0x4223AE: up to 8 shown, with the AI's with the most points; then the 8 shown with the most points first, each
	// swapped with the row at its place. (With fewer than 8 rows the game writes before its array: no save has so
	// few merchants, and here the swap is left out.)
	for (int k = humans; k < kShownRows; ++k) {
		const int ai = best(0, [](const RankingEntry& r) { return !r.shown; });
		if (ai >= 0) {
			rows[size_t(ai)].shown = true;
		}
	}
	for (int k = 0; k < kShownRows; ++k) {
		const int found = best(k, [](const RankingEntry& r) { return r.shown; });
		if (found >= 0) {
			std::swap(rows[size_t(k)], rows[size_t(found)]);
		}
	}
	return rows;
}

uint16_t fn_4220b0(const SaveGame& save, bool with_reputation) {
	const std::vector<RankingEntry> rows = fn_4220d0(save, false, with_reputation);
	return rows.empty() ? 0 : rows[0].merchant;
}

}  // namespace p3::data
