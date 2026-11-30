#include "town_minimap.hpp"

#include <algorithm>

#include "p3data/game_fixes.hpp"
#include "p3data/town_buildings.hpp"

namespace p3::app {

const std::array<uint8_t, 256> kMinimapTable = [] {
	std::array<uint8_t, 256> t{};
	for (int i = 0; i < 256; ++i) {
		t[size_t(i)] = uint8_t(i < 0x5D ? 0x5D - i / 13 : i < 0x99 ? i : (i / 13 - 0x67) & 0xFF);
	}
	return t;
}();

bool minimap_colour(uint32_t type, uint8_t owner, const std::array<uint32_t, 256>& owner_colours, bool town,
	uint32_t& argb) {
	switch (type) {
	case 0x0: case 0x1: case 0x2: case 0x3: case 0x4: case 0x5: case 0x6: case 0x7: case 0x8: case 0x9: case 0xA:
	case 0xB: case 0x15: case 0x16: case 0x1B: case 0x29: case 0x2E: case 0x2F: case 0x30: case 0x31: case 0x37:
	case 0x52:
		argb = 0xFF004841u;
		return true;
	case 0xE:
		argb = 0xFF226192u;
		return true;
	case 0xF:
		return false;
	case 0x10: case 0x17: case 0x18:
		argb = 0xFFAB9F8Cu;
		return true;
	case 0x12:
		argb = town ? 0xFF226192u : 0xFF828282u;
		return true;
	case 0x13:
		argb = town ? 0xFF226192u : 0xFFFFFF00u;
		return true;
	case 0x14:
		argb = 0xFF1C5D19u;
		return true;
	case 0x2C:
		argb = 0xFF0A0099u;
		return true;
	case 0x2D:
		argb = 0xFF930012u;
		return true;
	default:
		if (type == 0x2A || type == 0x33 || (type >= 0x50 && type <= 0x69)) {
			argb = owner_colours[owner];
			return true;
		}
		argb = 0xFF5A832Du;
		return true;
	}
}

std::vector<uint8_t> minimap_rows_due(const std::vector<uint8_t>& changed) {
	std::vector<uint8_t> due = changed;
	if (!p3::data::fix_game_bugs()) {
		for (size_t y = 1; y < due.size(); ++y) {
			due[y - 1] |= changed[y] && !((y - 1) & 1);
		}
	}
	return due;
}

void make_minimap_rows(const MinimapSource& source, std::vector<uint32_t>& pixels, const std::vector<uint8_t>* rows) {
	const p3::data::TownMap& map = *source.map;
	const int cols = map.width;
	const int width = 2 * cols + 1;
	if (cols <= 0 || map.height <= 0 || pixels.size() < size_t(width) * size_t(map.height)) {
		return;
	}
	const p3::data::Image* picture = source.picture;
	const bool modulate = picture && picture->width > 0 && picture->height > 0 &&
		picture->rgba.size() >= size_t(picture->width) * size_t(picture->height) * 4;
	const uint32_t step_x = modulate ? (uint32_t(picture->width) << 16) / uint32_t(width) : 0;
	const uint32_t step_y = modulate ? (uint32_t(picture->height) << 16) / uint32_t(map.height) : 0;
	const std::vector<uint8_t> none;
	const std::vector<uint8_t>& owners = source.owners ? *source.owners : none;
	auto paint = [&](const std::vector<p3::data::TownCell>& layer, uint32_t* row, int x, size_t i, size_t owner_cell) {
		if (i >= layer.size() || layer[i].tile == 0) {
			return;
		}
		const auto it = source.tiles->find(layer[i].tile);
		if (it == source.tiles->end() || it->second.is_editor_marker()) {
			return;
		}
		const uint8_t owner = owner_cell < owners.size() ? owners[owner_cell] : p3::data::kNoBuildingOwner;
		uint32_t argb = 0;
		if (minimap_colour(it->second.type, owner, *source.owner_colours, source.town, argb)) {
			row[x] = (argb & 0xFF00FF00u) | ((argb >> 16) & 0xFFu) | ((argb & 0xFFu) << 16);  // (ARGB to ABGR.)
		}
	};
	auto paint_row = [&](const std::vector<p3::data::TownCell>& layer, uint32_t* row, int y) {
		const size_t base = size_t(y) * size_t(cols);
		int x = 0;
		if (y & 1) {
			paint(layer, row, x++, base, base);  // (0x59CA4E: an odd row's first pixel.)
		}
		for (int c = 0; c < cols; ++c) {
			paint(layer, row, x++, base + size_t(c), base + size_t(c));
			paint(layer, row, x++, base + size_t(c), base + size_t(c));
		}
		if (!(y & 1)) {
			// An even row's last pixel (0x59CCE9 → 0x59D780), its last cell's: the game reads a business's owner from the
			// next row's first cell (the column counter past the row); with fix_game_bugs() the cell's own.
			const size_t last = base + size_t(cols - 1);
			paint(layer, row, x, last, p3::data::fix_game_bugs() ? last : base + size_t(cols));
		}
	};
	for (int y = 0; y < map.height; ++y) {
		if (rows && (size_t(y) >= rows->size() || !(*rows)[size_t(y)])) {
			continue;
		}
		uint32_t* row = &pixels[size_t(y) * size_t(width)];
		std::fill(row, row + width, 0xFF000000u);  // (A cell with no tile: not in the game's maps.)
		paint_row(map.ground, row, y);
		if (modulate) {
			const uint8_t* src_row = &picture->rgba[size_t((uint32_t(y) * step_y) >> 16) * size_t(picture->width) * 4];
			for (int x = 0; x < width; ++x) {
				const uint8_t* s = src_row + size_t((uint32_t(x) * step_x) >> 16) * 4;
				const uint32_t d = row[x];
				uint32_t out = 0xFF000000u;
				for (int c = 0; c < 3; ++c) {
					const uint32_t dc = (d >> (8 * c)) & 0xFFu;
					out |= std::min(255u, 2 * ((uint32_t(kMinimapTable[s[c]]) * dc) >> 8)) << (8 * c);
				}
				row[x] = out;
			}
		}
		paint_row(map.objects, row, y);
	}
}

std::vector<uint32_t> shrink_minimap(const std::vector<uint32_t>& pixels, int width, int height, int to_width,
	int to_height) {
	std::vector<uint32_t> out(size_t(std::max(0, to_width)) * size_t(std::max(0, to_height)));
	if (width <= 0 || height <= 0 || to_width <= 0 || to_height <= 0 ||
		pixels.size() < size_t(width) * size_t(height)) {
		return out;
	}
	const uint32_t step_x = (uint32_t(width) << 16) / uint32_t(to_width);
	const uint32_t step_y = (uint32_t(height) << 16) / uint32_t(to_height);
	for (int y = 0; y < to_height; ++y) {
		const uint32_t* src = &pixels[size_t((uint32_t(y) * step_y) >> 16) * size_t(width)];
		for (int x = 0; x < to_width; ++x) {
			out[size_t(y) * size_t(to_width) + size_t(x)] = src[(uint32_t(x) * step_x) >> 16];
		}
	}
	return out;
}

std::vector<uint8_t> picture_mul_source(const p3::data::Image& image) {
	std::vector<uint8_t> mul(image.rgba.size());
	for (size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
		const uint8_t* p = &image.rgba[i];
		const int least = std::min({int(p[0]), int(p[1]), int(p[2])});
		const int a = std::max(0, 255 - 2 * least);
		for (int c = 0; c < 3; ++c) {
			mul[i + size_t(c)] = uint8_t(std::clamp(2 * int(p[c]) - 255 + a, 0, 255));
		}
		mul[i + 3] = uint8_t(a);
	}
	return mul;
}

}  // namespace p3::app
