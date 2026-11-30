#include "ripples.hpp"

#include <cstdlib>

namespace p3::data {

// @fn 0x59D940 the ripples' constructor: everything 0 and the clamp table *0x6E52C7 (−255..511 held to 0..255;
// std::clamp here). @fn 0x59D9E0 its destructor and @fn 0x59FBD0 its deleting one (the vectors').
// @fn 0x59DC40 the bend's clamp tables by the pitch (x held to 0..w − 1, y to 0..h − 1: std::clamp in for_each_bent).
// @skip 0x59EB00 the active and dead blocks' dirty rectangles (0x4BB130): the viewer draws everything each frame.
// Never called (copies of other functions' pieces): @skip 0x59E240 a block of the newest map zeroed, @skip 0x59E290 a
// block appended if in the grid and unlisted, @skip 0x59E340 and @skip 0x59E3A0 a block appended, @skip 0x59E3E0 the
// blocks under a rectangle appended, @skip 0x59E4A0 a dead block listed, @skip 0x59E4E0 a block taken out,
// @skip 0x59E510 the step without its bitmap and swap, @skip 0x59E600 the bitmap made again, @skip 0x59EEF0 and
// @skip 0x59EF20 a brush (5 × 5 of 0xFF at *0x6C4FD8) added >> a shift into the newest map.

int32_t game_sine16(uint8_t d) {
	static constexpr int32_t kQuarter[65] = {0, 1608, 3216, 4821, 6424, 8022, 9616, 11204, 12785, 14359, 15924, 17479,
		19024, 20557, 22078, 23586, 25080, 26558, 28020, 29466, 30893, 32303, 33692, 35062, 36410, 37736, 39040, 40320,
		41576, 42806, 44011, 45190, 46341, 47464, 48559, 49624, 50660, 51665, 52639, 53581, 54491, 55368, 56212, 57022,
		57798, 58538, 59244, 59914, 60547, 61145, 61705, 62228, 62714, 63162, 63572, 63944, 64277, 64571, 64827, 65043,
		65220, 65358, 65457, 65516, 65536};
	if (d < 0x80) {
		return d <= 0x40 ? kQuarter[d] : kQuarter[0x80 - d];
	}
	return -(d - 0x80 <= 0x40 ? kQuarter[d - 0x80] : kQuarter[0x100 - d]);
}

// @fn 0x59DA40 the maps and lists for the screen's size (both maps zeroed, both lists emptied; the remainders kept).
void RippleMap::resize(int width, int height) {
	if (width == width_ && height == height_) {
		return;
	}
	width_ = width;
	height_ = height;
	const size_t size = size_t(width + 2) * size_t(height + 2);
	maps_[0].assign(size, 0);
	maps_[1].assign(size, 0);
	now_ = 0;
	bitmap_.assign(size_t(bit_row() / 8) * size_t(height / 8 + 2), 0);
	blocks_.clear();
	dead_.clear();
}

// @fn 0x59DBE0 both lists emptied, both maps zeroed (a town or a battle shown).
void RippleMap::clear() {
	blocks_.clear();
	dead_.clear();
	std::fill(maps_[0].begin(), maps_[0].end(), uint8_t(0));
	std::fill(maps_[1].begin(), maps_[1].end(), uint8_t(0));
}

void RippleMap::append(int bx, int by, int bit) {
	if (int(blocks_.size()) < kMaxBlocks) {
		blocks_.push_back(Block{int16_t(bx), int16_t(by), bit});
	}
}

// @fn 0x59EDF0 a drop: the screen's pixel moved by the remainders, held to the map, set in the newest map; the
// blocks under the 8 × 8 from it (its own) appended.
void RippleMap::drop(int x, int y, uint8_t value) {
	if (width_ <= 0 || height_ <= 0) {
		return;
	}
	x += rem_x_;
	y += rem_y_;
	if (unsigned(x) >= unsigned(width_)) {
		x = x < 0 ? 0 : width_ - 1;
	}
	if (unsigned(y) >= unsigned(height_)) {
		y = y < 0 ? 0 : height_ - 1;
	}
	maps_[now_][at(x, y)] = value;
	for (int by = y / 8; by < (y + 8) / 8; ++by) {
		for (int bx = x / 8; bx < (x + 8) / 8; ++bx) {
			append(bx, by, bit_of(bx, by));
		}
	}
}

void RippleMap::wake(int bx, int by, int edge) {
	if (edge == 0 || bx < 0 || bx >= grid_w() || by < 0 || by >= grid_h()) {
		return;
	}
	const int bit = bit_of(bx, by);
	if (bit_set(bit)) {
		return;
	}
	append(bx, by, bit);
	set_bit(bit);
}

// @fn 0x59DD20 a block's step: its pixels in the older map from the newest's neighbours; its four neighbours woken by
// their touching edges in the older map (above, below, left, right); the sum of its new pixels.
int RippleMap::step_block(int bx, int by) {
	const std::vector<uint8_t>& a = maps_[now_];
	std::vector<uint8_t>& b = maps_[now_ ^ 1];
	const int px = bx * 8;
	const int py = by * 8;
	const size_t s = size_t(stride());
	int total = 0;
	for (int k = 0; k < 8; ++k) {
		const int x = px + k;
		int rows[10];
		size_t i = at(x, py - 1);
		for (int r = 0; r < 10; ++r, i += s) {
			rows[r] = int(a[i - 1]) + int(a[i]) + int(a[i + 1]);
		}
		i = at(x, py);
		for (int r = 0; r < 8; ++r, i += s) {
			const int around = rows[r] + rows[r + 1] - int(a[i]) + rows[r + 2];
			int v = (around >> 2) - int(b[i]);
			v -= v >> 7;
			v = std::clamp(v, 0, 255);
			b[i] = uint8_t(v);
			total += v;
		}
	}
	if (total == 0) {
		return 0;
	}
	const size_t top = at(px, py);
	int edge = 0;
	for (int k = 0; k < 8; ++k) {
		edge += b[top + size_t(k)];
	}
	wake(bx, by - 1, edge);
	edge = 0;
	for (int k = 0; k < 8; ++k) {
		edge += b[top + 7 * s + size_t(k)];
	}
	wake(bx, by + 1, edge);
	edge = 0;
	for (int k = 0; k < 8; ++k) {
		edge += b[top + size_t(k) * s];
	}
	wake(bx - 1, by, edge);
	edge = 0;
	for (int k = 0; k < 8; ++k) {
		edge += b[top + 7 + size_t(k) * s];
	}
	wake(bx + 1, by, edge);
	return total;
}

// @fn 0x59E6E0 the step (the view's, 0x58C2D7, once for each step due).
void RippleMap::step() {
	dead_.clear();
	if (blocks_.empty()) {
		return;
	}
	std::fill(bitmap_.begin(), bitmap_.end(), uint8_t(0));
	auto take_out = [&](size_t i) {
		if (i + 1 < blocks_.size()) {
			blocks_[i] = blocks_.back();
		}
		blocks_.pop_back();
	};
	for (size_t i = 0; i < blocks_.size();) {
		if (bit_set(blocks_[i].bit)) {
			take_out(i);
		} else {
			set_bit(blocks_[i].bit);
			++i;
		}
	}
	for (size_t i = 0; i < blocks_.size();) {
		const Block block = blocks_[i];
		if (step_block(block.x, block.y) != 0) {
			++i;
			continue;
		}
		take_out(i);
		std::vector<uint8_t>& a = maps_[now_];
		for (int r = 0; r < 8; ++r) {
			const size_t row = at(block.x * 8, block.y * 8 + r);
			std::fill(a.begin() + std::ptrdiff_t(row), a.begin() + std::ptrdiff_t(row + 8), uint8_t(0));
		}
		if (int(dead_.size()) < kMaxBlocks) {
			dead_.push_back(Block{block.x, block.y, 0});
		}
	}
	now_ ^= 1;
}

// @fn 0x59F6E0 the scroll (the view's move, 0x592F4F): the game slides its maps' pointers in their ring and moves the
// bytes that wrap; the same as both maps shifted by the whole steps of 8, what comes in and the borders 0.
void RippleMap::scroll(int dx, int dy) {
	const int tx = rem_x_ + dx;
	const int ty = rem_y_ + dy;
	const int sx = tx >> 3;
	const int sy = ty >> 3;
	rem_x_ = tx & 7;
	rem_y_ = ty & 7;
	if (sx == 0 && sy == 0) {
		return;
	}
	const int moved_bit = sx + sy * bit_row();
	for (size_t i = 0; i < blocks_.size();) {
		Block& b = blocks_[i];
		b.x = int16_t(b.x - sx);
		b.y = int16_t(b.y - sy);
		b.bit -= moved_bit;
		if (b.x >= 0 && b.x < grid_w() && b.y >= 0 && b.y < grid_h()) {
			++i;
		} else {
			if (i + 1 < blocks_.size()) {
				blocks_[i] = blocks_.back();
			}
			blocks_.pop_back();
		}
	}
	dead_.clear();
	const int mx = sx * 8;
	const int my = sy * 8;
	if (std::abs(mx) >= width_ || std::abs(my) >= height_) {
		std::fill(maps_[0].begin(), maps_[0].end(), uint8_t(0));
		std::fill(maps_[1].begin(), maps_[1].end(), uint8_t(0));
		return;
	}
	for (std::vector<uint8_t>& map : maps_) {
		std::vector<uint8_t> moved(map.size(), 0);
		for (int y = 0; y < height_; ++y) {
			const int from_y = y + my;
			if (from_y < 0 || from_y >= height_) {
				continue;
			}
			for (int x = 0; x < width_; ++x) {
				const int from_x = x + mx;
				if (from_x >= 0 && from_x < width_) {
					moved[at(x, y)] = map[at(from_x, from_y)];
				}
			}
		}
		map.swap(moved);
	}
}

// @fn 0x59E8E0 the bend over a 32-bit surface of the screen's size, read and written in place (the view's drawing,
// 0x588A25: the back surface locked, the view's rectangle, offset 0).
void RippleMap::bend(uint8_t* pixels, int pitch, int ox, int oy, int left, int top, int right, int bottom) const {
	for_each_bent(ox, oy, left, top, right, bottom, [&](const Bent& b) {
		const uint8_t* src = pixels + size_t(b.sy) * size_t(pitch) + size_t(b.sx) * 4;
		uint8_t* dst = pixels + size_t(b.y) * size_t(pitch) + size_t(b.x) * 4;
		for (int c = 0; c < 3; ++c) {
			dst[c] = uint8_t(std::clamp(int(src[c]) - b.shade, 0, 255));
		}
	});
}

}  // namespace p3::data
