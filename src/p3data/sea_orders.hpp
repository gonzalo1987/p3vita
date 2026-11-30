#pragma once

#include <cstdint>
#include <vector>

#include "p3data/navigation.hpp"
#include "p3data/player_actions.hpp"
#include "p3data/savegame.hpp"

namespace p3::data {

class Sailing;

// The sea map's orders and the captains' replies (the rules; the viewer shows them): the game's sea map window
// *0x6CBDD8 sends the chosen ships with its right button (0x4565B4..0x456F54), checks them first (0x454F80) and keeps
// the ships that can't go, with why, in its list of replies [+0x2880], which it shows group by group in its message
// window (0x456F80; the answer 0x45AF00). The operations are the engine's (0x00).

// One group of the replies ([+0x2880]: 0x14 bytes each).
struct SeaReply {
	std::vector<uint16_t> ships;  // +0x0 (its count +0x4)
	std::vector<uint16_t> codes;  // +0x8: each ship's (0x454F80's)
	uint16_t kind = 0;  // +0xC: 0x456F80's case
	uint16_t key = 0;  // +0xE: a convoy's guide; for a ship alone the ships' count + 1 + the ship, or the ships'
					   // count for the codes 0, 5, 8 and 0xC (one group for all of them)
	MapPoint point{-1, -1};  // +0x10, +0x12: where they were sent (the direct send's [+0x28FC]); −1 none
};

struct SeaReplies {
	std::vector<SeaReply> groups;  // [+0x2880], [+0x292C] of them
	bool flag = false;  // [+0x2B2C]
	// After a «yes» to a group sent to the expedition's corner (sea_answer, 0x45B2A7): the convoy whose expedition's
	// window opens (the group's key's [+0x8]), −1 none. The caller takes it.
	int expedition = -1;
	// @fn 0x455700: `ship` with `code`; in a convoy (`in_convoy`) to its guide's group, else to its own group (none for
	// a ship that has one already) or, for the codes 0, 5, 8 and 0xC, to the common one (a ship there gets the new code).
	void add(const SaveGame& save, uint16_t ship, uint16_t code, bool in_convoy);
	// @fn 0x45B9C0: `ship` too large for where it was sent (0x45BCF0): the code 8 in the group keyed by the ship itself,
	// a new one with the case 8. (The game shows the replies then unless its message window is up: the caller.)
	void too_large(const SaveGame& save, uint16_t ship);
	// @fn 0x454B80 (after a «yes»: `ships` sent, `town` where, 0xFF for a point): a group of the case 1 put first with
	// those of the player's that still can't sail, each the first that applies in a town ([+0x39] below the towns):
	// sailors below 0x673660[type] 0, 0x5182B0 below 0 1, hull below 20 % with a captain 2, [+0x3F] below 1 3, the state 7 5;
	// one already in `town` sets it all right again (a slip: the group is dropped though it holds ships). True with none
	// (no group put).
	bool recheck(SaveGame& save, const std::vector<uint16_t>& ships, uint32_t town);
};

// @fn 0x45BCF0: whether a ship of `type` may go to the map point (x, y): the small ones (types 0, 1) anywhere; the
// others not in the 3 river areas (0x66D76C: the Rhine's, the Vistula's and Novgorod's river), but at a town there
// (0x446D50) whose StadtDaten row's byte [+0x2F] is 0.
bool sea_point_for_type(const SaveGame& save, const Sailing& sailing, int x, int y, int type);
// @fn 0x45BDC0: whether the map point (x, y) isn't frozen: at a town (0x446D50) its StadtDaten row's word [+0x2C]
// without 0x4000000, elsewhere not in a river area holding the symbol of a town so marked. The word is
// SituationDerStadtAmFluss (16 bits): never marked, the ice floes' slip; with the fixes, the town's own frozen bit
// [+0x2C8] (the roadmap's «Corregidos con el ajuste»).
bool sea_point_not_frozen(const SaveGame& save, const Sailing& sailing, int x, int y);
// A convoy's sailing date (0x5311D0 on its [+0x16] past the day's tick *0x6DE4B4: the day, the month 1..12, the year).
void sea_convoy_date(const SaveGame& save, uint16_t convoy, uint8_t& day, uint8_t& month, uint16_t& year);
// The largest type ([+0xE]) of a ship and its convoy's ships (0x451F6A..0x451FD0, 0x456DF0..0x456E4C).
int sea_convoy_type(const SaveGame& save, const SavedShip& ship);

// @fn 0x454F80 (from the direct send and the route by points with `flag` 0, the destination `town`, 0x28 for none; from
// the trade route page's «Activa», 0x48CE2D, with 1 and the route ship's town; `flag` into [+0x2B2C]): the chosen ships
// checked, each problem a reply (its code, SeaReplies::add); then each group added gets its case. False with no ship
// of the local player chosen or with a problem; true clears the flag. (The caller shows the replies if any.)
bool check_sea_order(SaveGame& save, SeaReplies& replies, const std::vector<uint16_t>& chosen, uint8_t town, bool flag);

// The direct send (0x4566C1..0x456F54: the player's right button with ships chosen, after the cross; `town` the
// town sent to, or 0x28 for a point; `point` where, [+0x28FC]): the chosen convoys' guides; the code 4 for each chosen
// convoy's member whose guide isn't chosen (the case 0xB if its convoy is in the state 0x16, else 0: «leave the
// convoy?»); check_sea_order; every group's point; then for each chosen ship of the player's, not in the state 0x13,
// 0x11 or 6, without a reply (its convoy's or its own) and not a member of a chosen guide's convoy: too large for the
// point (0x45BCF0 with the convoy's largest type) its reply (SeaReplies::too_large), frozen there (0x45BDC0) or a
// convoy without [+0x14] & 2 nothing, else the operation 0x00 {ship, the town or 0xFF, x, y}.
std::vector<OperationBytes> sea_send(SaveGame& save, const Sailing& sailing, SeaReplies& replies,
	const std::vector<uint16_t>& chosen, uint8_t town, MapPoint point);

// A point of the route by points (0x4563D0..0x456512, the step [+0x291C]): for each chosen ship of the player's, not in
// the state 0x13, 0x11 or 6, the point not frozen (0x45BDC0; the largest type of its convoy is worked out and not
// used), the operation 0x0B {ship, step, x, y}.
std::vector<OperationBytes> sea_route_point(const SaveGame& save, const Sailing& sailing,
	const std::vector<uint16_t>& chosen, uint32_t step, MapPoint point);
// @fn 0x45A6B0 (each frame: the points key let go with points set; here the viewer's «Zarpar»): as the direct send,
// the chosen convoys' guides, the code 4 for their members whose guide isn't chosen (always the case 0 here),
// check_sea_order for the town 0xFF, every group without a point; then for each chosen ship (none of a reply's; a
// member of a convoy whose guide is chosen sends the guide): every point checked for its convoy's largest type
// (0x45BCF0; one refused, its reply 0x45B9C0 and the ship left), the last one for the ice (0x45BDC0; refused, the rest
// of the ships left too: a slip), a member of another chosen guide's convoy or a convoy without [+0x14] & 2 left, else
// the operation 0x0B {ship, −1}: it sails its points. (The points then cleared, [+0x291C] and [+0x2B1E]: the caller.)
std::vector<OperationBytes> sea_send_points(SaveGame& save, const Sailing& sailing, SeaReplies& replies,
	const std::vector<uint16_t>& chosen, const std::vector<MapPoint>& points);

// The expedition's corner of the sea map, where the direct send to a point goes on an expedition (0x455CD3: x
// 0x45..0x75, y 0x5CC..0x6C7: the red arrow at the map's lower left), and the one a captain's «yes» takes for it
// (0x45B2A7: y 0x5B9..0x694, not the same: a point sent there below 0x694 then sails instead; a slip, as the game;
// with fix_game_bugs() the «yes» takes the send's corner).
bool sea_expedition_corner(MapPoint p);
bool sea_expedition_reply_corner(MapPoint p);
// What the send to the corner does (sea_send_corner).
struct SeaCornerSend {
	bool refused = false;  // «Only single convoys can be sent on an expedition.» (*0x6A1278) in the message window
	int expedition = -1;  // The convoy whose expedition's window opens, −1 none
	std::vector<OperationBytes> ops;  // Each refused ship's route by points cleared (0x0B {ship, 100000})
};
// 0x455D0A..0x4562BC (the direct send with ships chosen, its point in the expedition's corner; `town` the town there,
// 0x446D50, 0x28 for none): more than one ship chosen, or one out of a convoy or not its guide, refused (the message,
// each its route by points cleared; the caller drops the points being drawn, [+0x291C]); else the chosen checked
// (check_sea_order with the flag 0), every group's point the corner's, and, the ship the player's, with no group of
// its guide's holding one of its convoy's ships and the convoy his own alone ([+0x14] & 2), the expedition's window
// for the convoy. (The caller shows the replies if any.)
SeaCornerSend sea_send_corner(SaveGame& save, SeaReplies& replies, const std::vector<uint16_t>& chosen, uint8_t town,
	MapPoint point);

// @fn 0x45AF00 (the replies' window closed; `yes` its first button): with the flag [+0x2B2C], «yes» the operation 0x68
// {the first ship's convoy's guide, or the ship, 1}; else by the first group's case, «yes» sending: 0 (leave the convoy)
// and 7 (an outrigger) each ship (0x00 to the group's point, the town there by 0x446D50 or 0xFF; with no point the
// route by points' sail, 0x0B with −1); 2, and 3 for the code 4, the group's key (the convoy's guide) alone (the point
// in the expedition's corner, x 0x45..0x75 and y 0x5B9..0x694, the expedition's window instead: SeaReplies::expedition);
// 4 (repairs stop) each ship too large for the point its reply (0x45B9C0), the others as 0.
// Then the group goes and, after «yes» in the cases 0, 4 and 7, recheck with its ships (the town for 7, 0xFF for the
// others). The case 5 leaves it (no group has it). Returns the operations; the caller shows the next group.
std::vector<OperationBytes> sea_answer(SaveGame& save, const Sailing& sailing, SeaReplies& replies, bool yes);

}  // namespace p3::data
