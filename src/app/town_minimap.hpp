#pragma once

// The town view's minimap as the game's minimap window makes it (@fn 0x59CEB0 with @fn 0x59CA00 and @fn 0x59D780):
// shared by the town view (a town, a battle's map at a town or a nest) and a sea battle's view.

#include <array>
#include <cstdint>
#include <vector>

#include "p3data/image.hpp"
#include "p3data/town.hpp"

namespace p3::app {

// The minimap window's table (its ctor @fn 0x59C200: [+0xC4]; the rest of its making is the viewer's panel's): below 93 93 − i / 13, 93..152 as they are, from 153
// 164 + (i − 153) / 13.
extern const std::array<uint8_t, 256> kMinimapTable;

// The colour of a cell's tile on the minimap (ARGB; false: the pixel left as it is), by its .let type (the tile
// types' +0x50; the tables 0x59CDA0 / 0x59CD70): the water 0xE, and in a town (the view's place [view+0xC324] below
// the towns' count) the reefs 0x12 and the sand banks 0x13 too, 0xFF226192 (outside a town 0x12 grey 0xFF828282, 0x13
// yellow 0xFFFFFF00); 0xF left as it is; 0x10, 0x17, 0x18 0xFFAB9F8C; the trees 0x14 0xFF1C5D19; 0x0..0xB, 0x15,
// 0x16, 0x1B, 0x29, 0x2E..0x31, 0x37, 0x52 0xFF004841; 0x2C 0xFF0A0099; 0x2D 0xFF930012; 0x2A, 0x33, 0x50..0x69 by
// the cell's owner (`owner_colours[owner]`); every other 0xFF5A832D.
bool minimap_colour(uint32_t type, uint8_t owner, const std::array<uint32_t, 256>& owner_colours, bool town,
	uint32_t& argb);

// What a minimap is made from: the view's layers, their tiles, each cell's owner ([view+0xC310]'s byte 3; none
// past it), the owners' colours, whether the view's place is a town, and the view's picture (nullptr: none, DETAILS 0).
struct MinimapSource {
	const p3::data::TownMap* map = nullptr;
	const p3::data::TileSet* tiles = nullptr;
	const std::vector<uint8_t>* owners = nullptr;
	const std::array<uint32_t, 256>* owner_colours = nullptr;
	bool town = true;
	const p3::data::Image* picture = nullptr;
};

// The pixels (RGBA32, little-endian ABGR words) of a (2 · cols + 1) · rows minimap, `pixels` that size; with `rows`
// (one byte a row) only those rows made again. Each row a cell two pixels (an odd row's first pixel its first cell's,
// an even row's last its last cell's: the game reads a business's owner there from the next row's first cell, with
// fix_game_bugs() the cell's own); first the ground layer's colours (a cell with no tile black), then the picture
// stretched to the minimap's size plain (the nearest pixel, (k · ⌊(w << 16) / width⌋) >> 16 across and the same down:
// ddraw_Dll.dll 0x5092E18 / 0x5093355), each byte through kMinimapTable and multiplied by two onto the cells' colours
// (blend mode 5: min(255, 2 · ⌊s · d / 256⌋)), then the objects' layer's colours.
void make_minimap_rows(const MinimapSource& source, std::vector<uint32_t>& pixels, const std::vector<uint8_t>* rows);

// The rows to make again for `changed` rows (without fix_game_bugs() the even row before one too: its last pixel reads
// that row's first cell).
std::vector<uint8_t> minimap_rows_due(const std::vector<uint8_t>& changed);

// A minimap bigger than the window shrunk to it as the window does (0x59D059..0x59D0E0: a texture of the window's
// size, the minimap stretched into it plain, the nearest pixel as above).
std::vector<uint32_t> shrink_minimap(const std::vector<uint32_t>& pixels, int width, int height, int to_width,
	int to_height);

// The view's picture (flags 0x5000010: the texture's blend mode 5, min(255, 2 · ⌊s · d / 256⌋) per channel) as a
// source for SDL's MUL blend (d · s + d · (1 − a)): each pixel a = 255 − 2 · its least channel (0 from mid grey up),
// s = 2 · c − 255 + a, so that s + 255 − a = 2 · c (a channel 128 or more above the least can't: s 255; none in the
// game's pictures but by a few levels). RGBA, the picture's size.
std::vector<uint8_t> picture_mul_source(const p3::data::Image& image);

}  // namespace p3::app
