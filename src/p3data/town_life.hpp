#pragma once

// The living town: the town view's creatures (the game's «creatures», docs/formats/lcr.md; re/emu/sesion50/README.md),
// as the game's view makes and steps them. None of it is in the save or changes the game: it is the view's. The game
// steps them with the CRT's rand(), the one the simulation uses too (so on the PC the town on screen changes the
// game's random numbers: roadmap, section 8); here they take a random of their own (TownLife::rand).
//
// Done: the citizens walking the streets (0x595CA0 makes them when a town is shown; each frame 0x568C80 steps them:
// their class's +0x14, 0x559EB0 → 0x55B6A0 → 0x55C820 the free walk), coming into the town and leaving it by its land
// roads (0x55B1D0, 0x55B6A0) as each class's clocks say (0x596EE0, and when the town is shown 0x5963F3..); the
// children, the market's sellers and the juggler, the official, the rats with the plague, the land trade's carts; the
// town's dogs and cats and the wild animals outside the walls (0x58B1B0 when the town is shown; 0x57C240, 0x57E840),
// the birds (0x58A920; 0x563EF0) and the fish (each frame 0x58C6CB; 0x569560), each made again as one goes (0x593D50);
// the fisherman, made by his hut at work (0x555B00 → 0x59A420; 0x569E10).

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "p3data/lcr.hpp"
#include "p3data/savegame.hpp"
#include "p3data/town.hpp"

namespace p3::data {

// A town's points (iso/towns/N.spawn, the view's SpawnFormat, read by its town load 0x58EC.. into [+0xC688] and
// [+0xC69C]): groups of a tag (0 outside the walls, the wild animals'; 1 inside, the citizens' and the town's
// animals'; 2..4 to be seen), each group's cells. False if the bytes don't make whole groups.
using TownCell2 = std::array<int, 2>;
bool parse_town_spawn(const uint8_t* data, size_t size, std::vector<std::vector<TownCell2>>& out);

// A town's paths (iso/towns/N.nodes, NodesFormat, into [+0xC658] and [+0xC670]): groups of a tag, each a list of
// polylines in the town's pixels: tag 0 the ships' way in from the sea's edge, 1 the land roads into the town, 2
// out of it, 3 and 4 to be seen.
using TownPath = std::vector<TownCell2>;
bool parse_town_nodes(const uint8_t* data, size_t size, std::vector<std::vector<TownPath>>& out);

// What the creatures read of the town on screen.
struct LifeMap {
	int width = 0;  // 128 (the view's [+0xC314])
	int height = 0;  // 226 ([+0xC318])
	std::vector<uint8_t> ground;  // y · width + x: the ground tile's .let type ([+0xC308])
	std::vector<int16_t> object;  // the object's .let type there, −1 none ([+0xC30C], its whole footprint)
	std::vector<uint8_t> grid;  // the town's grid ([0x7A4] → [0x80C]: x · height + y; bit 0x80 inside the town)

	bool in(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
	bool inside(int x, int y) const {
		const size_t i = size_t(x) * size_t(height) + size_t(y);
		return in(x, y) && i < grid.size() && (grid[i] & 0x80) != 0;
	}
	uint8_t ground_at(int x, int y) const { return in(x, y) ? ground[size_t(y) * size_t(width) + size_t(x)] : 0; }
	int object_at(int x, int y) const { return in(x, y) ? object[size_t(y) * size_t(width) + size_t(x)] : -1; }
};

// What the citizens read of the town.
struct LifeTown {
	// Each group's residents (0x595CA0: the town's [0x2E4 − 4 · group]): the beggars, the poor, the middle class, the
	// rich; one walker for every 50.
	std::array<uint32_t, 4> residents{};
	std::vector<std::vector<TownCell2>> spawn;  // N.spawn
	// The market's first 8 stalls (the town's [0x7D0..0x7DF], x, y; 0xFF none: left out), where 0x55D9D0 sends them.
	std::vector<TownCell2> stalls;
	// The buildings 0x55D9D0 sends them to: the town's list [0x764], then each of its offices' [+0x2CE] (along
	// [0x784] by [+0x2CA]), in that order: each record's cell (x, y) and its type.
	std::vector<std::array<int, 3>> buildings;
	// Each group's other figure ([0x2F4 − 4 · group]): its walkers come in by the roads the more often the more its
	// residents pass it, and go the more often the more it passes them (0x596EE0).
	std::array<uint32_t, 4> passed{};
	std::vector<std::vector<TownPath>> nodes;  // N.nodes: the tag 1 roads in, the tag 2 roads out (3 each)
	bool plague = false;  // [0x2C8] & 8: one walker for every 100 residents, no children
	// The children walking (0x595F0F, 0x5978EC): each class's mood ([0x300 + 2k], s16) by its residents ([0x2D8 +
	// 4k]) summed, at least 0, + 9999, / 10000; none with the plague.
	uint32_t children = 0;
	uint32_t total = 0;  // [0x2D4]: with the plague, a rat for every 50
	bool official = false;  // [0x76C] & 2: the town's official comes out to read (0x5984E0)
	uint8_t official_face = 0x20;  // where he reads facing (0x677958 by the town's map)
	// The carts: the town's index, every town's place on the world map (0x6DDB90 + 0x34 · its number 0x6DE4B8:
	// StadtSymbolXPos, YPos) and the land trade's convoys (the event 0x0C) told ([+0xB] & 1) of this town: leaving it
	// (the state 1, its [+0x8]) or unloading in it (the states 6 and 7, its [+0x9]).
	int index = -1;
	std::vector<TownCell2> world;
	struct Convoy {
		uint16_t event = 0;
		uint8_t to = 0;  // [+0x9]
		uint8_t state = 0;  // [+0x15]
		uint8_t counter = 0;  // [+0x16]
		bool here = false;  // leaving this town (state 1) or arriving at it (6, 7)
	};
	std::vector<Convoy> convoys;
	bool feeding_poor = false;  // [0x2C8] & 0x800000: the church feeds the poor (the beggars go to it)
	bool feast = false;  // a feast at the market (0x55D9D0: the world's tick − [0x2D0] or an announced one within 0x300)
	// The fish (0x58C6D9): the fisherman's huts' productivity (the town's s16 [0x898], P3Modding's facility 5 [+0x8],
	// read unsigned): above 1000 15 fish, above 500 10, else 5; 40 off a town (index −1).
	uint16_t fishing = 0;
	bool frozen = false;  // [0x2C8] & 0x4000000: the port frozen (the ice floes, 0x58C886; 0x57A9B9)
	uint8_t weather = 0;  // [0x9C4]: 1 fog, 2 rain, 4 snow (the view's weather, 0x58F51B)
};

// The map the creatures read: the town drawn (each cell's ground and object .let types, the editor's marks left
// out as the game's town files have none) and the town's grid.
LifeMap life_map(const TownMap& town, const TileSet& tiles, const std::vector<uint8_t>& grid);
// Its cell `i` (y · width + x) made again from the town drawn (a redraw: only the cells that changed).
void life_map_cell(LifeMap& map, const TownMap& town, const TileSet& tiles, size_t i);
// What the citizens read of the save's town, but its points (N.spawn of its template_map(), from the archive).
LifeTown life_town(const SaveGame& save, size_t town);

// The town's pixel at the middle of a cell (0x58CFB0: x · 34 + 17, + 17 on odd rows; y · 11 + 10).
TownCell2 life_cell_pixel(int x, int y);
// The cell under a town's pixel (0x58D030 with the view's DetectBitmap: SaveGame::TownView::point_cell, of the
// geometry set_life_view gave; without the game's data, the tests, the nearest diamond).
TownCell2 life_pixel_cell(int x, int y);
// The town view's geometry for life_pixel_cell (the save's, SaveGame::town_view: load_game_scripts); kept as a copy.
void set_life_view(const SaveGame::TownView& view);
// The cell next to (x, y) in a direction (0x58B740: 256ths, 0 north, clockwise; 0x20, 0x60, 0xA0, 0xE0 the grid's
// neighbours, the others two rows or a column away). False off the map.
bool life_neighbour(int& x, int& y, uint8_t direction, int width, int height);

// The weather's tint over the town view (0x58F4E0 each frame, drawn by 0x58FF40): colours as 0xAARRGGBB, each byte
// moved on its own.
// 0x58F3C0: each byte's step from `current` towards `target`, ±`speed` (0 where they are equal), into `step`; the
// steps that takes (the most of (|difference| + speed − 1) / speed).
int tint_steps(uint32_t current, uint32_t target, uint8_t speed, uint32_t& step);
// 0x58F440: each byte's step to reach `target` in `count` steps (its difference / count away from 0, at least ±1; 0
// where they are equal), into `step`; all 0 when the count's low byte is 0.
void tint_split(uint32_t current, uint32_t target, int count, uint32_t& step);
// 0x58FC91 (inline in 0x58F4E0): each byte moved by its step (signed), not past its target's.
uint32_t tint_move(uint32_t current, uint32_t target, uint32_t step);

// The view's weather tint ([view+0xC174..+0xC1B4]): the weather's kind sets its targets (0x58F4E0), and the colours
// go to them a step of 2 at a time (the others in as many steps), one step every 200 ms once the last one's sweep down
// the view is done (or at once when a town is shown).
struct WeatherTint {
	uint32_t target = 0x00FFFFFF;  // [+0xC174]: the fog texture's colour the weather asks for
	uint32_t colour = 0x00FFFFFF;  // [+0xC178]: the colour the fog texture is drawn in over the view
	uint32_t previous = 0x00FFFFFF;  // [+0xC1A8]: the colour before the last step, drawn where its sweep hasn't been
	uint32_t over_target = 0xFFFFFFFF;  // [+0xC17C]
	uint32_t over = 0xFFFFFFFF;  // [+0xC180]: the buildings drawn again over the fog through their fog maps
	uint32_t banks_target = 0;  // [+0xC1B0]
	uint32_t banks = 0;  // [+0xC1AC]: the fog banks' colour
	uint32_t step = 0;  // [+0xC18C]: each byte's step (signed)
	uint32_t over_step = 0;  // [+0xC190]
	uint32_t banks_step = 0;  // [+0xC1B4]
	uint32_t due = 0;  // [+0xC188]: the next step
	uint32_t swept_at = 0;  // [+0xC1A4]: when the sweep last moved
	// [+0xC194]: what the sweep has still to cover (x0, y0, x1, y1 in the view, its top left 0, 0), in `previous`.
	std::array<int, 4> rect{};
	int texture = -1;  // [+0xC330]: the fog texture's number (iso.ini's FogTexBase + rand() % FogTexCnt), −1 none
	bool rect_empty() const { return rect[0] >= rect[2] || rect[1] >= rect[3]; }
};

// A creature of the town view.
struct Creature {
	int cls = 0;  // Its LCR class (0 the poor, 1 the middle class, 2 the rich, 3 a child, 4 a beggar, 5 a market
	// seller, 6 the juggler...).
	int group = -1;  // The citizens' group (0 the beggars, 1 the poor, 2 the middle class, 3 the rich), −1 none.
	const LcrAnim* look = nullptr;
	uint16_t id = 0;  // [+0x16]
	int32_t x = 0;  // [+0xC], [+0x10]: the town's pixels, 16.16
	int32_t y = 0;
	uint8_t dir = 0;  // [+0x14]: the direction it faces (256ths, 0 north, clockwise)
	uint8_t frame = 0;  // [+0x15]: the frame of its direction shown
	// [+0x20]: where it may walk (0x55A290).
	bool street_first = true;  // [+0x24]: keep to the streets while it is on one
	bool outside = false;  // [+0x25]: walks outside the town (the grid's bit 0x80 clear)
	bool cart_pass = false;  // [+0x26]
	uint8_t radius = 0;  // [+0x27]
	bool on_street = false;  // [+0x28]: it was on a street when tested (grass then barred)
	// [+0x2C]: its animation (0x557340).
	uint32_t frame_due = 0;  // [+0x30]: when its next frame is due
	uint8_t seq = 2;  // [+0x34]: the sequence playing (its id | a mode in the bits 0xE0)
	uint8_t next_seq = 2;  // [+0x35]: the one after it
	uint16_t done = 0;  // [+0x38]: the milliseconds walked of its step
	uint16_t total = 0;  // [+0x3A]: its step's milliseconds
	uint8_t target = 0;  // [+0x3C]: the direction it turns to
	uint8_t wish = 0;  // [+0x3D]: the direction towards its goal
	int32_t step_x = 0;  // [+0x40], [+0x44]: 16.16 pixels a millisecond
	int32_t step_y = 0;
	int32_t stuck = 0;  // [+0x48]
	uint16_t goal_x = 0;  // [+0x50], [+0x52]: its goal, the town's pixels
	uint16_t goal_y = 0;
	bool sidestep = false;  // [+0x54]
	uint8_t countdown = 0;  // [+0x55]
	uint8_t left_turns = 0;  // [+0x56]
	uint8_t right_turns = 0;  // [+0x57]
	uint32_t church = 0;  // [+0x4C]: the tick the church fed the poor (a beggar's)
	// [+0x58..+0x74]: a walker on a road.
	TownCell2 corner_a{};  // [+0x58], [+0x5C]: the corner's two cells' middles when the road turns a right angle
	TownCell2 corner_b{};  // [+0x60], [+0x64]
	uint8_t road = 0;  // [+0x68]: its road (of its mode's tag)
	uint8_t point = 0;  // [+0x69]: the road's point it walks to
	uint8_t mode = 0;  // [+0x6A]: 0 free in the town, 1 coming in by a road (tag 1), 2 leaving by one (tag 2); the
	// viewer's for the other classes: 3 a market seller or the juggler at his place, 4 the official, 5 a rat, 6 a cart,
	// 7 an animal, 8 a bird, 9 a fish, 10 the fisherman (his path of the tag 4 in `road`), 11 a figure moved from outside,
	// 12 a ship figure's pennant, 13 an effect on the water (class 0x12 of the water list: a wave 0x50, an ice floe 0xC7),
	// 14 a snowflake, 15 a raindrop, 16 a fog bank, 17 an effect among the strips (class 0x12 not of the water list:
	// the smoke 0x24), 18 .. 23 the siege's (a soldier, an engine, an effect, a projectile, a splinter, a gate), 24 a
	// warning sign (class 0x22)
	uint8_t corner = 0xFF;  // [+0x6B]: 0xFF to be worked out, 0 none, 1 and 2 the corner's halves
	bool entered = false;  // [+0x6C]: coming in, it reached the town (it walks free at the next point)
	bool flee = false;  // [+0x6D]: hurrying from a siege (not yet)
	int32_t lane_x = 0;  // [+0x70], [+0x74]: aside from the carts on its road (0x570BA0; no carts yet)
	int32_t lane_y = 0;
	uint8_t counter = 0;  // The juggler's [+0x2C], the official's, the rat's and the animals' [+0x38]: down a frame
	uint8_t face = 0;  // The official's [+0x41]: where he reads facing
	bool back = false;  // The official's [+0x38]: walking back along his path
	uint8_t reads = 0;  // The official's [+0x40]: the rounds of his reading left
	uint8_t act = 2;  // An animal's [+0x3A]: what it is to do at its sequence's end (2 walk, 3 rest, 0xB run)
	uint8_t alt = 0;  // A bird's [+0x2C]: how high it flies (its picture that far up and a fifth of it to the left)
	uint8_t alpha = 0;  // A fish's [+0x3B]: how much it is seen (drawn at half that alpha, its colours by it); a
	// wave's [+0x30], its alpha
	bool appearing = true;  // A fish's [+0x3C]: coming up (false: fading away, then it goes)
	uint8_t turns_left = 0;  // A fish's [+0x3A]: its choices left (3 to 5) before it fades away
	// A cart (the coachman's [+0x38..+0x64]): its convoy's event (−1 none), whether it arrives, its convoy's progress
	// (0..255) and when it was read, its road's length in x pixels and how far it has gone, its last and next points
	// of the road's lane, the lane's points, its way (one of the diagonals).
	int event = -1;  // [+0x64]
	bool arriving = false;  // [+0x3A]
	uint8_t progress = 0;  // [+0x4C]
	uint32_t progress_at = 0;  // [+0x44]
	uint32_t length = 0;  // [+0x40]
	uint32_t gone = 0;  // [+0x48]
	uint8_t last_point = 0;  // [+0x39]
	uint8_t points = 0;  // [+0x3B]
	uint8_t way = 0;  // [+0x58]
	bool gone_away = false;  // [+0x5A]
	uint16_t owner = 0;  // A pennant's [+0x24]: its ship figure (it goes with it, 0x56CD50)
	// An effect's number's low byte (class 0x12: 0x50 a wave, 0xC7 an ice floe, 0xC3..0xC6 a footprint) and its fade (0x57AF40, 0x57A91C): the
	// alpha's speed in 1000ths a ms ([+0x34]), the ms before it starts ([+0x3C]) and its rest ([+0x38]).
	uint8_t effect = 0;
	int32_t fade_speed = 0;
	uint32_t fade_delay = 0;
	int16_t fade_rest = 0;
	// A snowflake's drift ([+0x25]: −30..29 to the side; 0x80 melting) and fall ([+0x26]: 41..60; its alpha while
	// melting); a raindrop's ([+0x20], [+0x22]: 8.8, their high bytes [+0x21] its drift and [+0x23] its fall, the line it
	// is drawn as from its place).
	int16_t drift = 0;
	int16_t fall = 0;
	bool melting = false;
	uint16_t rise = 0;  // An effect's [+0x2E] (with its look's number's 0x20): drawn that far up (the smoke's).
	int32_t move_x = 0;  // An effect's [+0x40], [+0x44]: its motion, 16.16 a ms (0x57AA36).
	int32_t move_y = 0;
	std::vector<TownCell2> cells;  // The cells its strips stand on (0x593540): what it blocks, where each is drawn.
	bool indexed = false;  // Its cells counted in the cells' index (TownLife::occupants_), as one of the list's.
	// A siege's creature (part 9): the number 0x590610 made it with; a soldier's ([+0x59] the town's, [+0x5A], [+0x5B]
	// its gate, [+0x60], [+0x64] the effect it carries, [+0x6C], [+0x6E] its cell, [+0x7A], [+0x7B] its look's kind: 0
	// the army's, 1 the town's, 2 a sack; [+0x80] how near it stops, [+0x82], [+0x84] its place's offset, [+0x86] its
	// pace, [+0x88], [+0x89] a patrol and which, [+0x8C] its foe, [+0x90] its look's index).
	uint32_t number = 0;
	bool town_side = false;
	uint8_t s5a = 0;
	uint8_t gate = 0;
	uint8_t s60 = 0;
	uint16_t carried = 0;
	uint16_t cell_x = 0;
	uint16_t cell_y = 0;
	uint8_t s7a = 0;
	uint8_t look_kind = 0;
	uint16_t near = 0;
	int16_t off_x = 0;
	int16_t off_y = 0;
	uint8_t pace = 0x80;
	bool patrol = false;
	uint8_t patrol_k = 0;
	uint16_t foe = 0;
	uint8_t look_index = 0;
	uint16_t ammo = 0;  // A trebuchet's or the ram's [+0x2E]: its life (the army's tick caps it, 0x6297BE).
	uint8_t state = 0;  // A trebuchet's, the ram's or the gate's [+0x2C]: wrecked.
	// The ram's [+0x30], a trebuchet's [+0x60]: the milliseconds of its way still to catch up (the army's [+0x58C] as
	// the scene was built while it arrived), hidden while it does.
	uint32_t until = 0;
	// A trebuchet's way (0x564AC0): [+0x3C] its phase (0 on its road in, 1 to its place, 2 standing there, 3 back along
	// its road, 4 back to its road), [+0x3D] its road's point, [+0x3E] the way it turns to, its goal in goal_x and
	// goal_y ([+0x40], [+0x42]: the town's pixels), its place's cell ([+0x46], [+0x47]), where it left its road
	// ([+0x48], [+0x4A]), [+0x6A] catching up, [+0x6C] its next puff of smoke (the view's clock), [+0x74] its fire (an
	// effect). Its road in `road` ([+0x44]), its step's milliseconds in done and total ([+0x4C], [+0x4E]), its cell in
	// cell_x and cell_y ([+0x50], [+0x54]), its aim in aim_target, aim_code, aim_x, aim_y ([+0x58], [+0x5C], [+0x66],
	// [+0x68]), the frames it holds in `hold` ([+0x64]).
	uint8_t phase = 0;
	uint8_t road_point = 0;
	uint8_t heading = 0;
	uint8_t stand_x = 0;
	uint8_t stand_y = 0;
	uint16_t back_x = 0;
	uint16_t back_y = 0;
	bool catching = false;
	uint32_t smoke_due = 0xFFFFFFFF;
	uint16_t fire = 0;
	// A gate of the town in a siege (class 0x19, mode 23): [+0x2E] the attacked one, [+0x2F] its road in (the tag 1
	// road passing within 5 of it, else 0), [+0x30] its break begun (its look's frames quartered); `frame_shift` its own
	// frames' time quartered (with fix_game_bugs()); its strips put 11 pixels lower (the gates facing in) or higher (out)
	// than it is drawn (`strip_dy`, 0x57D663).
	bool gate_attacked = false;
	uint8_t gate_road = 0;
	bool gate_broke = false;
	uint8_t frame_shift = 0;
	int8_t strip_dy = 0;
	bool s70 = false;  // A soldier's [+0x70]: a step begun from its cell (its grid's byte there taken as it goes).
	int16_t aim_x = 0;  // A shooter's [+0x7C], [+0x7E]: the point it aims at (0x561520), [+0x78] its kind (+ 0x80).
	int16_t aim_y = 0;
	uint8_t aim_code = 0;
	uint16_t aim_target = 0;  // [+0x74]: the creature it aims at (itself for a building or the gate).
	uint8_t hold = 0;  // A shooter's [+0x89]: the frames it still holds before it shoots.
	// A town's soldier on the walls (part 9): its gate's list (s5a [+0x5A] its steps from the gate, gate [+0x5B] which,
	// s7a [+0x7A] the steps it means to stand at, s79 [+0x79] its way along the walls away from the gate, next_id
	// [+0x5C] the next one in the list).
	uint8_t s79 = 0;
	uint16_t next_id = 0;
	uint16_t climber = 0;  // A ladder soldier's [+0x88]: the army's swordsman it called up its ladder (0x571DA0).
	bool dying = false;  // A soldier's [+0x58]: hit (dying or dead).
	uint16_t dead_time = 0;  // A soldier's [+0x68]: lying dead, 0xFFFF down by 16 a ms of its pace (fading below 0x8000).
	// A projectile's way: from (its [+0x38], [+0x3A]) to its aim (aim_x, aim_y: [+0x3C], [+0x3E]), its length
	// ([+0x34]), how far it has gone ([+0x30], 16.16), its arc's height ([+0x2E]), its heights from and to ([+0x40],
	// [+0x41]); its height now in `rise` ([+0x2D]: drawn that much higher).
	int16_t from_x = 0;
	int16_t from_y = 0;
	uint16_t way_length = 1;
	uint32_t way_done = 0;
	uint8_t arc = 0;
	uint8_t height_from = 0;
	uint8_t height_to = 0;
	// A warning sign (class 0x22, mode 24): [+0x29] its level, its colour's green (drawn 0xFFFF0000 | level << 8: red
	// at 0, yellow at 255); [+0x28] its frame moved on and it not put again since (it goes at its next step). Its cell
	// in cell_x, cell_y ([+0x20], [+0x24]), its next frame due in frame_due ([+0x2C]).
	uint8_t level = 0xFF;
	bool stepped = false;
	// A port figure's bob (the class 0x0D's [+0x3C], [+0x40]: 0x56D5D9..), added only where it is drawn (its place,
	// which the ripples and the drawing's order read, without it).
	int8_t bob_x = 0;
	int8_t bob_y = 0;

	int px() const { return int(x >> 16); }
	int py() const { return int(y >> 16); }
	// The direction of its look shown (0x557340: (dir · directions + 0x80) >> 8, wrapped).
	size_t direction_index() const;
	const LcrFrame* current() const;
};

// What the siege's view (part 9) reads of the world: the besieging army of the town shown (the engine's, read only:
// what the game's view writes of it is the scene's own, TownLife's), the world's tick (*0x6DE4B4) and a tick's
// milliseconds (*0x6DFBC4), the siege object's [+0x0] (the tick its last ransom was paid), and the town's building
// records the view reads by the army's indexes (0x51F1F0: null past the town's [0x776]).
// A warning sign wanted this frame (0x59BAF0 → 0x59BC90): a business's building at the cell (x, y), its tile's size in
// cells (its [+0x2A] and [+0x2B]: cols up-left, rows up-right), the sign's level (business_signs).
struct WarningSign {
	int x = 0;
	int y = 0;
	int cols = 1;
	int rows = 1;
	uint8_t level = 0;
};

struct SiegeWorld {
	bool present = false;  // the town shown has a besieging army (its siege object's [+0x8])
	int town = -1;
	SiegeArmyMemory army;
	uint32_t tick = 0;
	uint32_t ms_per_tick = 234;
	uint32_t ransom_tick = 0;
	// The town's soldiers on duty ([0x998..0x99B]: the watch, the bowmen, the crossbowmen, the musketeers): 0x6311E0
	// reads the town's own, 0x631A50 the army's copies ([+0x232 + 4·k]).
	std::array<uint8_t, 4> guards{};
	// The town's walls' list ([0x768], each record's next below the records' count [0x776]) and their level (0x5252F0:
	// a piece of the walls standing has [+0x2] = 0xFF less it).
	uint16_t walls_head = 0xFFFF;
	uint16_t record_count = 0;
	uint8_t walls_level = 0xFF;
	uint32_t pitch = 0;  // The town's pitch in store ([0x40]): its soldiers on the walls pour it (0x560970, 0x55E918).
	const std::vector<BuildingRecord>* records = nullptr;
	// The army's targets ([+0x250]: each entry's record's cell, its works and type).
	struct Target {
		int x = 0;
		int y = 0;
		uint8_t pending = 0;
		uint8_t type = 0;
	};
	std::vector<Target> targets;
	// The army's target ([+0x250]'s entry [+0x6C]: its record's cell; −1 none): what the view aims at.
	int target_x = -1;
	int target_y = -1;
	const BuildingRecord* record(uint32_t i) const {
		return records && i < records->size() ? &(*records)[i] : nullptr;
	}
};
SiegeWorld siege_world(const SaveGame& save, size_t town, const SiegeArmyMemory* army = nullptr);

// The siege's view of the army (the army's fields only the game's view writes, kept by offset as the game's: the
// scene, 0x62C730; see town_life_siege.cpp): its creatures by number (0 none) where the game keeps pointers.
using SiegeScene = GameMemory<0x650>;

class TownLife {
public:
	// The citizens' looks by class (the LCR files of iso/lcr/files.lst in its order: the class's static array, e.g. the
	// poor's *0x6E1770); the siege's (8..0xB the soldiers, 0x15 the trebuchet, 0x16 the ram, 0x17 the projectiles, 0x19
	// the gate, 0x20 the ladder soldier, 0x22 the warning sign, 0x23 the prince, 0x24 his squire) too.
	std::array<std::vector<const LcrAnim*>, 0x25> people;
	// Every effect's look (class 0x12, *0x6E2E70 in the list's order with its number *0x6E2E74 and its size, the
	// look's [+0x4]): what 0x57A150 picks from by an effect's number (the siege's tents 0x80, fire 0xB0, smoke 0x24...).
	std::vector<const LcrAnim*> effect_looks;

	// The siege's view (0x631A50, from the view's frame for the army of the town shown; `w.present` false: the scene
	// taken away, 0x62F5A0): built the first time (0x62C730), its trebuchets and the target's smoke and fire.
	void siege_frame(const SiegeWorld& w);
	// What the game's view writes into the besieging army that the simulation reads too, given back to the engine (the
	// user's choice, 2026-11-28: as the game with the besieged town on screen; the moments are the viewer's, whose
	// creatures take a random of their own): each kind's soldiers gone off the map at the road's start in a retreat
	// (0x55F5C4: its troops [+0x21E + 4·k] one less each, while any), the ammunition [+0x4] zeroed by a town's
	// swordsman wrecking the ram (0x577E77), the ransom's countdown [+0x3C] zeroed by the scene built while the army
	// arrives (0x62C927) and its trebuchets [+0x22E] one less each, while any, for one gone off the map at its road's
	// start in a retreat (0x565A12). Taken after each frame (apply_siege_writes, below the class).
	struct SiegeWrites {
		std::array<uint16_t, 4> troops_off{};
		uint16_t trebuchets_off = 0;
		bool ammo_zeroed = false;
		bool ransom_zeroed = false;
	};
	// The view's options set again (0x599E40, after the options screen: game_options): the animations switched
	// ([view+0xC594], P2.cfg's DETAILS from 1: off 0x58B5F0, on 0x58A920 and 0x58B1B0), then the weather at once
	// (0x59A059).
	void options_set();
	// [view+0xC594]: the view's animations (0x599E40's sixth switch: P2.cfg's DETAILS from 1).
	static bool animations();
	// Whether a walker (the modes 0..2) steps, or goes (walker_steps: 0x56EDB0).
	bool walker_steps(const Creature& c) const;
	SiegeWrites take_siege_writes() {
		const SiegeWrites w = siege_writes_;
		siege_writes_ = SiegeWrites();
		return w;
	}
	// A point of the army's tick where the game runs its view's scene (SaveGame::siege_view_points; `w.army` the army as
	// it was there).
	void siege_point(uint32_t at, const SiegeWorld& w);
	const SiegeScene& siege_scene() const { return scene_; }
	// Whether a siege's soldier (mode 18) is drawn, its strips and shadow (@fn 0x55E070 the shadow, @fn 0x55E0E0 the
	// strips: its class's +0x60 with nothing carried, [+0x64]); its strips drawn, a town's one on the walls 57 pixels up,
	// the army's moved by their place's offset ([+0x82], [+0x84]): soldier_lift, soldier_shift; the army's shadow moved so
	// too. @fn 0x55E250, @fn 0x55E430: a soldier's strips put (made, moved): on the walls ([+0x59]) its frame's 70 up and
	// its place 13 lower, 57 up in all (soldier_lift).
	bool soldier_shown(const Creature& c) const;
	static int soldier_lift(const Creature& c) { return c.mode != 18 ? 0 : c.town_side ? 0x39 : -int(c.off_y); }
	static int soldier_shift(const Creature& c) { return c.mode != 18 || c.town_side ? 0 : int(c.off_x); }
	// The flow field's distance at a cell (0x62B9C0: spread until it reaches it, then its half; 0xFFFF without the
	// field): what the army's soldiers walk down.
	uint16_t siege_distance(int x, int y);
	// The waves' looks (the effects of class 0x12 numbered 0x50) and the ice floes' (0xC7) by their size
	// (LcrAnim::variant, 1..3).
	std::array<const LcrAnim*, 4> wave_looks{};
	std::array<const LcrAnim*, 4> floe_looks{};
	// The snowflakes' looks (class 0x1D: `schneeflocke0..4`, *0x6E2E34; their two parameters *0x6E2E38: how likely to
	// melt, by how much a frame).
	std::vector<const LcrAnim*> flake_looks;
	// The fog banks' looks (class 0x1C: `nebel01..03`, *0x6E2DF4 in the list's order) and the fog texture's numbers
	// (iso.ini's FogTexBase and FogTexCnt: [view+0xC1B8], [view+0xC1BC]).
	std::vector<const LcrAnim*> fog_looks;
	int fog_tex_base = 100;
	int fog_tex_count = 1;
	// The footprints' looks (class 0x12, `fussspur_*`, by their number less 0xC3: 0xC3 a left foot, 0xC4 a right one,
	// 0xC5, 0xC6 small ones).
	std::array<const LcrAnim*, 4> footprint_looks{};
	// The smoke's look (class 0x12, `brandrauch`, the effect numbered 0x24: a burning building's flames' and a fallen
	// one's).
	const LcrAnim* smoke_look = nullptr;
	// 0x590610 → 0x57A150 for the effect 0x24 (`rise` its number's third byte: the flame's height / 4 from 0x550A70, 0
	// from 0x599040 and 0x620CC1): a puff of smoke at the town's point (`x16`, `y16`, 16.16), its creature 48 pixels lower
	// (0x57A2C4: so that it stands before what burns) and drawn as much and `rise` higher (0x579D96..); played once, then
	// gone (0x57A8C0), moving by (`move_x`, `move_y`) (16.16 a ms: a damaged ship's, by the port's wind). `alpha` its
	// [+0x30], drawn as a grey that dark (0x579D6B; a ship's by its hull); 0x550A70 and 0x599040 never set it (the
	// heap's leftover, whatever it held): taken as 0xFF there, the picture as it is. Added after the creatures' next step.
	void smoke(int32_t x16, int32_t y16, uint16_t rise, uint8_t dir, uint8_t alpha = 0xFF, int32_t move_x = 0,
		int32_t move_y = 0);
	// The snow shown ([view+0x504], the season's mode: 2..5 the snow's levels): the footprints only then.
	void set_snow(int mode) { snow_mode_ = mode; }

	// A town shown (0x595CA0's first part): its walkers made again.
	void start(const LifeMap& map, const LifeTown& town, uint32_t now);
	// A battle's map shown (0x58A310, the town's battle map or a pirate nest's): the creatures gone, none made (no
	// walkers, animals nor birds), the weather's tint reset (0x59B410). `town` a LifeTown of no town (its view's
	// [+0xC324], the place | 0x80, past the towns: nobody, 40 fish, no carts, no weather (0x58F51B), no ice floes
	// (0x58C873)); then each frame its own: the flames' smoke, a building's fall, the towers' pennants, the fish, the waves.
	void start_battle(const LifeMap& map, const LifeTown& town, uint32_t now);
	// The buildings changed (the town drawn again): the map and the destinations, the walkers kept.
	void update_map(const LifeMap& map, const LifeTown& town) {
		map_ = map;
		walls_grid_ok_ = false;
		town_ = town;
	}
	// One frame (0x568C80): `elapsed` the milliseconds since the last one (at most 1000), `view` the camera's
	// rectangle in the town's pixels (x, y, w, h: whether a walker is seen).
	void step(uint32_t now, uint32_t elapsed, const std::array<int, 4>& view);
	// The world's time for the carts: its tick (a new one reads the convoys again), the milliseconds a tick lasts
	// (*0x6DFBC4) and whether a battle sets its pace (3375 ms, *0x6DFC1C).
	void set_world_time(uint32_t tick, uint32_t ms_per_tick, bool battle_time) {
		world_tick_ = tick;
		ms_per_tick_ = ms_per_tick ? ms_per_tick : 1;
		battle_time_ = battle_time;
	}
	// The town read again at a new tick (its residents, plague, feast, convoys...; its points and paths kept).
	void update_town(const LifeTown& town) {
		std::vector<std::vector<TownCell2>> spawn = std::move(town_.spawn);
		std::vector<std::vector<TownPath>> nodes = std::move(town_.nodes);
		town_ = town;
		town_.spawn = std::move(spawn);
		town_.nodes = std::move(nodes);
		sync_carts(false);
	}
	// The walkers of a group in the town, coming in and leaving (the view's [+0xC5B8], [+0xC5C0], [+0xC5C8]).
	int count(int group, uint8_t mode) const;
	const std::vector<Creature>& creatures() const { return creatures_; }
	// The creature of the number `id` (the view's [+0x3FC][id]), null if none.
	// A port figure's bob (Creature::bob_x, bob_y).
	void set_bob(uint16_t id, int x, int y) {
		for (Creature& c : creatures_) {
			if (c.id == id) {
				c.bob_x = int8_t(x);
				c.bob_y = int8_t(y);
			}
		}
	}
	const Creature* find(uint16_t id) const {
		for (const Creature& c : creatures_) {
			if (c.id == id) {
				return &c;
			}
		}
		return nullptr;
	}
	void clear() {
		creatures_.clear();
		occ_reset();
		precip_count_ = 0;
		fog_banks_.fill(0);
		made_.clear();
		doomed_.clear();
	}
	// The weather's tint (0x58F4E0) and the fog banks ([view+0xC334]: 20 rows of 5 columns, their numbers; 0 none).
	const WeatherTint& tint() const { return tint_; }
	const std::array<uint16_t, 100>& fog_banks() const { return fog_banks_; }
	// The siege view's sounds (the game's 0x595B00 on the town view, from its soldiers, engines, gate, projectiles,
	// splinters and towers): each list's variants (the sound's, 0x443690: 0 without sound; unset, none), and the sounds
	// asked since the last take_sounds(), a sample at a pixel of the town. The variant takes this view's rand() where
	// the game takes the world's, in the game's order.
	struct SoundRequest {
		int x = 0;
		int y = 0;
		int sample = 0;
	};
	std::function<int(int list)> sound_variants;
	std::vector<SoundRequest> take_sounds() { return std::exchange(sounds_, {}); }
	// The water ripples' drops the effects asked for since the last take (0x57A363..0x57A3C3: an effect numbered 0 or 2,
	// a splash, drops at its pixel and the ones left of it, above it and above to the left: the view's 0x5986A0), at
	// the town's pixels (their 16 bits).
	std::vector<std::array<int, 2>> take_ripple_drops() { return std::exchange(ripple_drops_, {}); }
	// A fisherman's hut at work asks for its fisherman (0x59A420, from its step 0x555B00 with its cell's point, the
	// town's pixels): if a path of the tag 4 still free starts within 304 pixels of it, one made on the nearest free
	// path (0x569C20) and its number given; else 0.
	uint16_t spawn_fisherman(int x, int y);
	// A creature taken away (the hut's fisherman when it stops: the view's list's +0x4).
	void remove_creature(uint16_t id);
	// A figure some other piece of the view moves (mode 11: the port's ships, class 0x0D, 0x620BD0 and 0x56B140): made
	// at (x, y) facing `dir` with its look's frame 0, and put elsewhere (drawn again only when anything changed).
	uint16_t add_figure(int cls, const LcrAnim* look, int32_t x, int32_t y, uint8_t dir);
	void move_figure(uint16_t id, const LcrAnim* look, int32_t x, int32_t y, uint8_t dir);
	// A ship figure's pennant (class 0x1E, mode 12; the figure's start 0x56C7B0 makes it through 0x590610 at the
	// figure's place moved by its look's pennant point): 0x568DD0 starts it with a frame at random, the view's wind as
	// its direction and its first frame due within a frame's time; 0x568EA0 waves it; 0x568E40 moves it with its
	// figure (0x56B140); it goes with its figure (0x56CD50: remove_creature).
	uint16_t add_pennant(const LcrAnim* look, uint16_t owner, int32_t x, int32_t y);
	void move_pennant(uint16_t id, int32_t x, int32_t y);
	// The view's wind ([+0x598] its direction, 256ths of a turn, and [+0x599] its strength; 0x613070 each frame:
	// PortScene::wind), what the pennants turn to and how fast they wave.
	void set_wind(uint8_t dir, uint8_t strength) {
		wind_dir_ = dir;
		wind_strength_ = strength;
	}

	// The town view's warning signs (0x59BAF0's tail, each frame after the creatures' step and the weather: which ones by
	// business_signs, each with its tile's size): each put at its building or kept there (0x59BC90, 0x57FF20), then
	// every sign stepped (0x57FFB0). Not called without the player's office in the town (the game then leaves them).
	void warning_signs(const std::vector<WarningSign>& signs);

	// The viewer's own random (MSVC's rand(): the game's walkers use the CRT's, the simulation's).
	uint32_t rand_state = 1;
	int rand();

private:
	LifeMap map_;
	LifeTown town_;
	std::vector<Creature> creatures_;
	uint16_t next_id_ = 1;
	uint32_t now_ = 0;
	uint32_t elapsed_ = 0;
	std::array<int, 4> view_{};
	std::array<uint32_t, 4> arrive_due_{};  // [+0xC5D0]: each group's next walker coming in by a road
	std::array<uint32_t, 4> leave_due_{};  // [+0xC5E0]: each group's next walker leaving
	uint32_t tick_due_ = 0;  // [+0xC5F0]: 0x596EE0's next round (every 1558 ms)

	bool roads() const;
	const TownPath* road_path(int tag, int index) const;
	Creature make_walker(int group, int32_t x, int32_t y, uint8_t dir, uint32_t mode_word);
	bool start_road(Creature& c, int road, bool arriving);
	bool road_walk(Creature& c);
	void set_steps(Creature& c, uint8_t dir) const;
	void prefill_roads();
	void life_tick();
	void place_performers();
	uint32_t official_due_ = 0;  // [+0xC598]: when the official comes out (0 out now)
	void official_target(Creature& c) const;
	bool official_walk(Creature& c);
	bool rat_walk(Creature& c);
	// The tag 4 paths free for a fisherman ([view+0xC59C]: each set at the town's load, 0x58EF26; a fisherman takes his,
	// 0x569DAD, and nothing gives it back: with fix_game_bugs() remove_creature does).
	std::vector<uint8_t> fisher_free_;
	void fisher_target(Creature& c) const;
	bool fisher_walk(Creature& c);
	uint8_t wind_dir_ = 0;
	uint8_t wind_strength_ = 0;
	bool pennant_wave(Creature& c);
	bool warning_sign_step(Creature& c);
	// The waves (0x58C345..0x58C6B5): when the next is due ([view+0xC62C]) and the two counters that walk the map's
	// 13 · 13 parts ([view+0xC630], [view+0xC631]); the frame's time unclamped ([view+0x414]).
	uint32_t wave_due_ = 0;
	uint8_t wave_col_ = 0;
	uint8_t wave_row_ = 0;
	uint32_t raw_elapsed_ = 0;
	void spawn_waves();
	// The ice floes made for the frozen port ([view+0xC63C]: 0x58C8A5, cleared when it thaws).
	bool floes_made_ = false;
	void spawn_floes();
	bool water_effect_step(Creature& c);
	bool strip_effect_step(Creature& c);
	// The footprints in the snow (0x55B030; 0x55D0B0 the walkers' in their free walk, 0x57C61E.. the dogs' and cats',
	// 0x57EC12.. the wild animals'), each time a creature's frame is about to change, while within 200 pixels of the view.
	int snow_mode_ = 0;
	std::vector<Creature> made_;  // The footprints made during the creatures' step, added after it.
	void footprint(uint8_t effect, int x, int y, uint8_t dir, bool on_walls = false);
	bool near_view(const Creature& c) const;
	void walker_footprints(const Creature& c, bool on_walls = false, int ox = 0, int oy = 0);
	void animal_footprints(const Creature& c);
	// The rain and snow (the view's [+0xC6F0..+0xC7CC]): the weather's kind ([view+0xC184]: 2 rain or snow, 1 the
	// plague, 3 fog, 0 none), its tint and fog banks; the falling ones ([+0xC7BC]), the most ([+0xC7CC]: 50 with
	// rain or snow, 0x58B090), the count when the view last stood ([+0xC7C0]), the time between new ones ([+0xC7C4]) and
	// when the next is due ([+0xC7C8]); the camera of the last frame (its scroll, [view+0xC5F8], [view+0xC5FC]).
	int weather_kind_ = 0;
	WeatherTint tint_;
	std::array<uint16_t, 100> fog_banks_{};
	std::vector<SoundRequest> sounds_;
	std::vector<std::array<int, 2>> ripple_drops_;  // take_ripple_drops'.
	// A sound of the list at the town's pixel (x, y) when it has variants (0x443690), its variant by rand() (sounds_).
	void sound(int list, int x, int y);
	int precip_count_ = 0;
	int precip_max_ = 0;
	int precip_last_ = 0;
	uint32_t precip_period_ = 0;
	uint32_t precip_due_ = 0;
	std::array<int, 4> last_view_{};
	bool last_view_set_ = false;
	// 0x58F4E0 (`at_once` its argument: when a town is shown, 0x58A68B; each frame P2.cfg's WEATHER < 3, the game's 3:
	// false); 0x59B410 (a town shown or left: the tint back to none, the fog banks gone); the fog banks (class 0x1C).
	void update_weather(bool at_once);
	void set_precip(int count, bool at_once);  // 0x58B090
	void make_view_creatures();  // 0x58A920, 0x58B1B0
	void drop_view_creatures();  // 0x58B5F0
	bool animations_on_ = true;  // [view+0xC594] as the view last set it.
	void reset_weather();
	void make_fog_banks();
	void remove_fog_banks();
	bool fog_drift(Creature& c);
	void spawn_precipitation();
	void precip_in(const std::array<int, 4>& rect, int count);
	std::array<int, 4> flake_rect(const Creature& c) const;
	bool seen(const std::array<int, 4>& r) const;
	bool flake_fall(Creature& c);
	bool drop_fall(Creature& c);
	bool spawn_rat(bool visible_check, bool no_grass);
	bool spawn_animal(int cls, bool out_of_sight, const LcrAnim* look, uint16_t id);
	bool spawn_bird(int32_t x, int32_t y, uint8_t dir, const LcrAnim* look, uint8_t alt, uint16_t id);
	bool bird_fly(Creature& c);
	TownCell2 out_of_sight_point(int margin_x, int margin_y);
	void spawn_fish();
	bool fish_swim(Creature& c);
	void replace(const Creature& gone);
	uint16_t new_id();
	bool animal_has(const Creature& c, uint8_t id) const;
	bool animal_walk(Creature& c);
	// The carts (the coachman, class 0x1F; 0x4D8F00 when the town is shown, 0x4E3A88 and 0x4E3CA9 as a convoy leaves or
	// unloads, 0x5708F0 at each tick, 0x570930 as it sets out or is done).
	uint32_t world_tick_ = 0xFFFFFFFF;
	uint32_t ms_per_tick_ = 234;
	bool battle_time_ = false;
	void sync_carts(bool shown);
	std::vector<std::pair<uint16_t, uint8_t>> carted_;  // The convoys (event, state) a cart was made for.
	void make_cart(const LifeTown::Convoy& convoy);
	TownCell2 lane_point(const Creature& c, int k) const;
	void cart_way(Creature& c) const;
	uint8_t lane_way(const Creature& c, int from, int step) const;
	bool cart_walk(Creature& c);
	uint16_t cart_distance(int x, int y, uint8_t road) const;
	bool perform(Creature& c);
	bool spawn_child(bool visible_check);

	// The siege (town_life_siege.cpp): the army's view fields (by offset, as the game's), the siege object's view part
	// (its [+0xC..+0x100F]: the gates' lists, the town's soldiers) and what the scene has of the world; the flow field
	// ([+0x59C]: a u16 a cell, 0 not reached, 0xFFFF barred) and its queue's nodes ([+0x5D8]: x, y, next).
	SiegeScene scene_;
	GameMemory<0x1024> siege_view_;
	SiegeWorld siege_w_;
	SiegeWrites siege_writes_;  // Since the last take_siege_writes (siege_w_.army has them already).
	std::vector<uint16_t> flow_;
	struct FlowNode {
		uint16_t x = 0;
		uint16_t y = 0;
		uint16_t next = 0;
	};
	std::vector<FlowNode> flow_nodes_;
	std::vector<uint8_t> siege_marks_;  // [+0x70]: a byte a cell (0x630CC0, 0x630D40)
	const SiegeArmyMemory& army() const { return siege_w_.army; }
	uint16_t flow_at(int x, int y) const;
	bool flow_in(int x, int y) const { return map_.in(x, y); }
	bool siege_walkable(int x, int y, bool groups);  // 0x62B410
	void flow_reset();  // 0x62B830
	void flow_target(int x, int y, bool groups);  // 0x62B860
	void flow_seed(bool groups);  // 0x62BE90
	void flow_push(int x, int y);  // 0x632A20
	bool flow_pop(uint16_t& x, uint16_t& y);  // 0x632E90
	void flow_expand();  // 0x633060 (0x62B9C0's loop)
	void flow_bar(int x, int y);  // 0x62BD50
	void flow_relax(int x, int y);  // 0x62C0A0
	void siege_road(uint16_t& x, uint16_t& y);  // 0x62C630
	void siege_tent_cells();  // 0x62C340
	void siege_side_roads();  // 0x631730
	bool siege_path_ahead(int x, int y, uint8_t dir);  // 0x631940
	void siege_retreat_point();  // 0x630640
	void siege_tents(bool shown);  // 0x62DD70
	bool siege_cell_free(int x, int y, bool grass);  // 0x593580
	bool siege_place_ok(int x, int y, bool sword, bool second);  // 0x62F290
	void siege_ranks(int x, int y, bool all);  // 0x62D170
	void siege_build();  // 0x62C730
	void siege_take_away(bool all);  // 0x62F5A0
	uint16_t siege_make(int cls, uint32_t number, int x, int y, uint8_t dir);  // 0x590610 on the cell's middle
	uint16_t siege_effect(uint32_t number, int32_t x16, int32_t y16, uint8_t dir);  // 0x590610 (0x12) → 0x57A150
	void siege_fade(uint16_t id, uint32_t delay, int32_t speed);  // 0x57AF40
	Creature* creature(uint16_t id);
	void siege_target_fire();  // 0x631A50's end: the target's smoke and fire
	bool siege_attacking() const;  // [+0x3A] ≥ [+0x6A] or troops ([+0x21E])
	bool soldier_step(Creature& c);  // the siege's soldiers (classes 8..0xB, 0x20, 0x23: mode 18)
	bool soldier_walk(Creature& c, uint8_t mark, uint16_t lag, uint16_t near, bool f5, uint8_t f6);  // 0x55E8C0
	bool soldier_downhill(Creature& c, int x, int y, uint16_t near, uint8_t mark, uint8_t f6, uint16_t lag);
	bool soldier_may_enter(const Creature& c, int x, int y, uint8_t f6);  // 0x560850
	void soldier_begin(Creature& c, int x, int y);  // 0x560750
	bool patrol_step(Creature& c);  // 0x5790B0
	uint8_t shooter_choice(Creature& c, bool close);  // 0x561520
	uint8_t shooter_aim(Creature& c, bool near_shot);  // 0x560970
	bool soldier_can_step(const Creature& c, int x, int y, uint8_t dir);  // 0x561330
	uint8_t ladder_choice(Creature& c, bool close);  // 0x5719A0
	uint16_t projectile_make(int32_t x16, int32_t y16, uint32_t number, uint8_t type);  // 0x576990
	bool projectile_step(Creature& c);  // 0x576E80: mode 21
	uint8_t shooter_fire(Creature& c, uint8_t f);  // the shooters' +0x64
	void towers_fire();  // 0x62E970
	void tower_shot(size_t i, int px, int py, int tx, int ty);  // 0x62EDB0
	std::array<uint32_t, 64> tower_due_{};  // each target's [+0x4]: the view's clock when it may fire
	bool engine_step(Creature& c);  // a trebuchet (0x15) or the ram (0x16): mode 19
	// The trebuchet (class 0x15): its step (0x564AC0), its way to its goal (0x565E10) or to its road's next point
	// (0x565D70), a place to stand by its road (0x565F50 with 0x5661D0), its aim (0x5663D0), how near the nearest of its
	// aims is (0x5669D0), its frame's hold and shot (+0x50, 0x566E30), its sequence's end (0x566260), its four cells in
	// the army's grid (0x630CC0 / 0x630D40 with 8); the splinters it throws when wrecked (class 0x13: 0x57B640,
	// 0x57B8A0, mode 22).
	bool trebuchet_step(Creature& c);
	void engine_way(Creature& c, int px, int py);
	void engine_road_way(Creature& c, int px, int py);
	bool trebuchet_place(Creature& c, int x, int y, uint8_t dir);
	bool trebuchet_ground(int x, int y) const;
	uint8_t trebuchet_aim(Creature& c);
	uint32_t trebuchet_reach(const Creature& c, int px, int py);
	uint8_t trebuchet_frame(Creature& c, uint8_t f);
	void trebuchet_sequence_end(Creature& c);
	void engine_marks(int x, int y, uint8_t v, bool add);
	void engine_smoke_fire(Creature& c);
	// The ram (class 0x16): its step (0x5743A0), the gate two steps ahead (0x575730), its sequence's end (0x575810).
	bool ram_step(Creature& c);
	bool ram_at_gate(int x, int y, uint8_t dir) const;
	void ram_sequence_end(Creature& c);
	// The town's gates in a siege (class 0x19): made by the scene (0x630A80), started (0x57D380), stepped (0x57DC40);
	// the attacked one's frame by its strength (the army's [+0x0]); a walker coming in by its road (0x57DCBA..).
	void siege_gates();
	uint16_t gate_make(uint32_t number, int x, int y, uint8_t dir);
	bool gate_step(Creature& c);
	uint8_t gate_breaking(Creature& c);
	bool walker_coming(uint8_t road) const;
	uint32_t look_ms(const Creature& c) const;  // its look's frames' time (a gate's quartered, 0x57DE32)
	uint8_t gate_frame_shift_ = 0;  // The gates' look's frames' time quartered at each break (0x57DE32: for ever).
	void splinter_make(int32_t x16, int32_t y16, uint8_t dir);
	bool splinter_step(Creature& c);
	// The army's grid (0x630C40: the cell's byte at least `v`; 0x630CC0 / 0x630D40 `v` added or taken), only while the
	// army attacks.
	bool army_mark_at(int x, int y, uint8_t v) const;
	void army_mark(int x, int y, uint8_t v, bool add);
	uint16_t army_gate_distance(int x, int y) const;  // 0x630760
	bool siege_effect_step(Creature& c);  // a siege's effect (class 0x12 among the strips): mode 20
	// The town's soldiers (the defenders): its swordsmen round a cell (0x6307B0), its shooters along the walls from
	// the gates (0x6311E0), the gates' lists linked again (0x631120 / 0x630DC0), the shooters out of the gates
	// (0x631A50's middle), a soldier's place in its gate's list (0x5614E0), its step along the walls (0x560CB0), whether
	// it shows (0x561140, 0x561280), a creature gone from the scene's lists (0x634D80 / 0x62DFB0).
	bool siege_on() const;  // 0x633AE0: the town shown's army there and attacking
	void town_swordsmen(int x, int y);  // 0x6307B0
	void wall_shooters();  // 0x6311E0
	// The town's soldiers on duty without the army attacking (its watch [0x998] about the town, its shooters
	// [0x999..0x99B] on the walls): made when the town is shown (`periodic` false) or kept to their numbers each 1558 ms.
	void town_guards(bool periodic);  // 0x5960E9.., 0x597BD6..
	void town_peace_shooters(bool periodic);  // 0x59A6A0
	bool guards_due_ = false;  // A town just shown: its soldiers made at the siege view's first frame (0x5960E9).
	// A point within 50 pixels round the view (the game's test of what would be seen: 0x59A4F0, 0x596EE0, 0x59A6A0).
	bool in_view_margin(int x, int y) const {
		return x + 50 >= view_[0] && x <= view_[0] + view_[2] + 50 && y + 50 >= view_[1] && y <= view_[1] + view_[3] + 50;
	}
	void gates_relink();  // 0x631120
	void gate_link(Creature& c, int x, int y, bool keep);  // 0x630DC0
	void gates_out();  // 0x631A50 (0x631C93..0x6322FB)
	void queue_place(uint16_t id, uint8_t v);  // 0x5614E0
	bool wall_walk(Creature& c, int x, int y, uint8_t mark);  // 0x560CB0
	bool wall_way(int x, int y, uint8_t dir) const;  // 0x561080
	bool wall_clear(int x, int y) const;  // 0x561280
	bool wall_shows(const Creature& c, bool screen) const;  // 0x561140 (the shooters' +0x60)
	bool walls_near(const Creature& c, int x, int y) const;  // 0x55EB73..0x55EC4C
	mutable std::vector<uint8_t> walls_grid_;  // walls_near's cells near a piece of the walls, this frame's
	mutable bool walls_grid_ok_ = false;  // (Checked this frame.)
	mutable uint64_t walls_key_ = 0;  // Of the list the grid was made from.
	bool soldier_wander(Creature& c, uint8_t f, uint32_t walked, const TownCell2& cell, uint8_t mark);  // 0x55EEF9..
	void siege_forget(const Creature& c);  // 0x634D80 / 0x62DFB0
	void siege_hit(int px, int py);  // 0x62FB90: who a projectile's end kills
	void sword_strike(Creature& c);  // 0x577CB0: a swordsman's blow's end
	uint8_t sword_choice(Creature& c);  // 0x577FB0: the swordsman's +0x58
	// The ladder's top: a ladder soldier calls the nearest free swordsman of the army up (0x571DA0) when a defender
	// stands at the gate on its side (0x571ED0); the swordsman goes to it and climbs (0x579380); a defender there pours
	// pitch (0x560970's, an effect carried at [+0x64]) that brings the climber down (0x561F60).
	void ladder_call(Creature& c);  // 0x571DA0
	bool ladder_defended(const Creature& c);  // 0x571ED0
	uint8_t sword_to_ladder(Creature& c);  // 0x579380
	void pitch_hit(const Creature& carrier);  // 0x561F60
	std::vector<uint16_t> doomed_;  // Creatures taken away during the creatures' step, removed after it.

	bool spawn_cell(bool inside, bool visible_check, bool no_grass, TownCell2& out);
	bool cell_free(int x, int y, bool no_grass, uint16_t id) const;
	bool cell_walkable(const Creature& c, int x, int y, bool land, bool creatures) const;
	bool can_go(Creature& c, uint8_t dir, bool land, bool creatures) const;
	void flee_road(Creature& c);  // 0x55C4A0
	const Creature* walker_at(const Creature& c, int x, int y) const;
	bool visible(const Creature& c) const;
	void place(Creature& c);
	// The cells' index (the game's [view+0xC310]: each cell's creatures, 0x559970 the next): how many of the list's
	// creatures' cells (their strips') are on each cell of the map, kept as they move (place), come (occ_sync: those of
	// the list not yet counted, when the list has more than are counted) and go (erase_at); a test of a cell looks at it
	// first and scans the creatures only when the cell has some (part 10: the scans were n² with a siege's soldiers).
	mutable std::vector<uint16_t> occupants_;
	mutable size_t occ_counted_ = 0;  // How many of the list are counted.
	void occ_cells(const Creature& c, int by) const;
	void occ_sync() const;
	void occ_reset();
	uint16_t occ_at(int x, int y) const;
	void erase_at(size_t i);
	uint8_t anim_start(Creature& c, uint8_t request);
	uint8_t anim_step(Creature& c, uint8_t* counter = nullptr);
	void sequence_end(Creature& c);
	void soldier_sequence_end(Creature& c);  // 0x55FFC0, 0x571350
	void choose_goal(Creature& c);
	uint8_t wish_dir(Creature& c) const;
	void begin_step(Creature& c, int cx, int cy);
	bool walk(Creature& c);
};

// The view's writes into the besieging army of `town` (TownLife::take_siege_writes) put in the engine's
// (SaveGame::siege_extras[town].army): the troops of each kind one less as many times, while any; the ammunition and
// the ransom's countdown zeroed. Nothing without an army there.
void apply_siege_writes(SaveGame& save, size_t town, const TownLife::SiegeWrites& w);

}  // namespace p3::data
