#pragma once

// The town view's water ripples ([view+0x5A0]: the class 0x59D940..0x59FBD0, 0xBBCC bytes, vtable 0x677BE4): height
// maps of a byte per pixel of the screen, worked out only in their active blocks of 8 × 8 pixels. A drop (0x59EDF0)
// sets one pixel, each step (0x59E6E0) spreads the waves and lets them die out, the view's scroll (0x59F6E0) moves
// them with the town and the bend (0x59E8E0) shifts and shades the water already drawn under them. The view drops them
// where its port's ships move and steps them by time (0x58C108..); [view+0x524] (P2.cfg's DETAILS from 2) turns them
// on.
//
// The game keeps its three maps in one ring of memory whose pointers slide with the scroll; here two maps of their own,
// each with its border of a pixel, which gives the same values. The screen's size has to be a multiple of 8 (the
// game's are: its blocks past the last whole one would read outside the maps).

#include <algorithm>
#include <cstdint>
#include <vector>

namespace p3::data {

// The game's sine in 16.16 of a direction in 256ths (a quarter of 65 values, round(65536 · sin), mirrored: *0x675788,
// the same as *0x67AF88), as its ripples' drops take it (a docked ship's bob 0x56D93B..0x56D987, a sinking ship's
// circles 0x620465..).
int32_t game_sine16(uint8_t d);

class RippleMap {
public:
	// A block in the lists: its column and row of blocks and its bit in the bitmap ([+0x34 + 8k]: two words and a
	// dword).
	struct Block {
		int16_t x = 0;
		int16_t y = 0;
		int32_t bit = 0;
	};
	static constexpr int kMaxBlocks = 4000;  // 0xFA0, both lists'.

	// 0x59DA40 (w, h): when the size changes, the maps (zeroed) and the lists (empty) again; else nothing.
	void resize(int width, int height);
	// 0x59DBE0: both lists emptied, both maps zeroed.
	void clear();
	// 0x59EDF0: the pixel (x, y) of the screen (moved by the scroll's remainders, held to the map) set to `value` in the
	// newest map; its block appended to the list (no check: the step drops the twice listed).
	void drop(int x, int y, uint8_t value);
	// 0x59E6E0 with 0x59DD20 for each block (its argument, the view's step interval, unused): the bitmap made again
	// from the list (a block listed twice taken out), then each block (also those appended meanwhile): each of its
	// pixels in the older map set to the clamp of (its 8 neighbours in the newest) / 4 less its own value, less that
	// / 128; its neighbours whose touching edge isn't all 0 appended; one that came to 0 taken out (the last block into
	// its place), its pixels in the newest map zeroed and listed as dead. Then the two maps swapped.
	void step();
	// 0x59F6E0 (the view moved by dx, dy pixels): the remainders take the move; its whole steps of 8 move both maps
	// (what comes in, 0) and the blocks (those moved out taken out); the dead list emptied.
	void scroll(int dx, int dy);

	// What the bend does to the screen's pixel (x, y): it takes the pixel (sx, sy) (held to the screen) less `shade`
	// in each colour byte (held to 0..255).
	struct Bent {
		int x = 0;
		int y = 0;
		int sx = 0;
		int sy = 0;
		int shade = 0;
	};
	// 0x59E8E0's walk (its pixels, offset and clip, without the pixels): each active block in the list's order, its
	// rows and in each its pixels within [left, right) × [top, bottom), the map at the screen's pixel plus (ox, oy):
	// with c, r and d the older map there, at its right and below it, the source x + 2 · ((r − c) / 4), y + (d − c) / 2
	// (truncated toward 0), the shade d − c.
	template <typename F>
	void for_each_bent(int ox, int oy, int left, int top, int right, int bottom, F&& f) const;
	// 0x59E8E0 (pixels, x, y, rect, pitch): the bend done on 32-bit pixels of the screen's size (the same buffer is read
	// and written: a source may be a pixel already bent, as the game's). The fourth byte of each pixel kept.
	void bend(uint8_t* pixels, int pitch, int ox, int oy, int left, int top, int right, int bottom) const;

	int width() const { return width_; }
	int height() const { return height_; }
	int remainder_x() const { return rem_x_; }  // [+0xBBC4]
	int remainder_y() const { return rem_y_; }  // [+0xBBC8]
	const std::vector<Block>& blocks() const { return blocks_; }
	const std::vector<Block>& dead() const { return dead_; }  // ([+0x30], [+0x7D34]: only the x and y kept.)
	// The maps with their border ((width + 2) · (height + 2), the pixel (x, y) at (y + 1) · (width + 2) + x + 1): the
	// newest ([+0x18]) and the older ([+0x1C] = [+0x24], the one the bend reads).
	const std::vector<uint8_t>& newest() const { return maps_[now_]; }
	const std::vector<uint8_t>& older() const { return maps_[now_ ^ 1]; }
	bool active() const { return !blocks_.empty(); }

private:
	int stride() const { return width_ + 2; }
	size_t at(int x, int y) const { return size_t(y + 1) * size_t(stride()) + size_t(x + 1); }
	int grid_w() const { return width_ / 8; }
	int grid_h() const { return height_ / 8; }
	int bit_row() const { return ((width_ / 8 + 9) / 8) * 8; }  // The bitmap's bits a row.
	int bit_of(int bx, int by) const { return bx + (by + 1) * bit_row() + 1; }
	bool bit_set(int bit) const { return (bitmap_[size_t(bit >> 3)] & (0x80 >> (bit & 7))) != 0; }
	void set_bit(int bit) { bitmap_[size_t(bit >> 3)] |= uint8_t(0x80 >> (bit & 7)); }
	void append(int bx, int by, int bit);
	int step_block(int bx, int by);
	// The neighbour (bx, by) of a block, its edge in the older map summing `edge`: appended if in the grid, unlisted and
	// with an edge not all 0 (its bit set even with the list full).
	void wake(int bx, int by, int edge);

	int width_ = 0;
	int height_ = 0;
	int rem_x_ = 0;
	int rem_y_ = 0;
	int now_ = 0;  // Which of maps_ is the newest.
	std::vector<uint8_t> maps_[2];
	std::vector<uint8_t> bitmap_;
	std::vector<Block> blocks_;
	std::vector<Block> dead_;
};

template <typename F>
void RippleMap::for_each_bent(int ox, int oy, int left, int top, int right, int bottom, F&& f) const {
	const std::vector<uint8_t>& map = older();
	const int s = stride();
	for (const Block& b : blocks_) {
		const int x0 = std::max(b.x * 8 - rem_x_ - ox, left);
		const int y0 = std::max(b.y * 8 - rem_y_ - oy, top);
		const int x1 = std::min(b.x * 8 - rem_x_ - ox + 8, right);
		const int y1 = std::min(b.y * 8 - rem_y_ - oy + 8, bottom);
		for (int y = y0; y < y1; ++y) {
			const size_t row = at(rem_x_ + ox, y + rem_y_ + oy);
			for (int x = x0; x < x1; ++x) {
				const size_t i = row + size_t(x);
				const int c = map[i];
				const int dx = int(map[i + 1]) - c;
				const int dy = int(map[i + size_t(s)]) - c;
				const int sx = std::clamp(x + 2 * (dx / 4), 0, width_ - 1);
				const int sy = std::clamp(y + dy / 2, 0, height_ - 1);
				f(Bent{x, y, sx, sy, dy});
			}
		}
	}
}

}  // namespace p3::data
