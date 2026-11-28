#pragma once

#include <cstdint>

#include "p3data/savegame.hpp"

namespace p3::data {

// The ships in sight of the players' ships at sea: the two ships each one keeps ([+0x50] and [+0x52]), which the sea
// map lets it take as its target (the operation 0x0E: ship_pair_window.hpp sea_targets), and the storms it sees. The
// game runs it from its real-time loop, not from advance_time: twice after each advance of the time (the code 0xC4,
// 0x546A1C: 0x50DC50 after 0x530E80 and again); in a network game also at its start (0xC1, 0x5469B9, queued only by
// the lobby, 0x43D030) and, with the real-time object's [+0x928] that the 0xC1 sets, the second call goes through
// 0x549040 (0x5490DE, or 0x548860's 0x5488DA with a ticker line kept for a human merchant): roadmap section 8. Always
// with its sea map (*0x6CBDD8) and *0x6CC940, which it has in a game (without them 0x50DC50 does nothing).
// advance_game_tick runs it as the 0xC4 does in a game of one player.

// 0x50DC50 (thiscall on the ships object 0x6DD7A0): for the local player (*0x6DFC14; every human merchant in a
// network game, [0x6DF2F0] & 2), each of his ships: alone and sailing (0xF), or the guide of its convoy sailing,
// 0x50D2B0 on it; in another merchant's convoy (the convoy's [+0x0] not the ship's owner), 0x50D2B0 on the guide
// (whatever its state) and the guide's two ships copied; otherwise its two ships forgotten (0xFFFF). The flag 0x50D2B0
// gets (the local player's [+0x3B], the letters' «Event notification») sounds the sea map's alarm.
void fn_50dc50(SaveGame& save);

// 0x50D2B0 (thiscall on the ships object; the ship, the flag): the two ships the ship `index` keeps. One is kept while
// it sails (0xF) or flees (0x12, unless its [+0x138] is above 0) in the list by x ([+0xA] or [+0xC] a ship) within
// the distance² [0x6DD89C]; the second moves up to an empty first. Both kept: nothing more. Otherwise the list by x
// within [0x6DD89E] in x and y of the ship, towards smaller x then larger, other owners' ships only: a storm (0x15)
// of the 16 storm slots ([+0x39] below 0x10) gets its sea map countdown (the slot's [+0xA]) set to 0xFF; a ship not
// kept already that flees (0x12; towards smaller x, with [+0x138] 0) takes the first place (the first moves to the
// second) unless both are kept already, else the second if it isn't; one that sails (0xF) is scored by how its
// distance² changes when both move a step on their headings (0x50D2B0's tables), and the best ones, above the second
// one's score, go to the second place (the scores move as a list of two, the places not: the game's way). At the end
// a storm in a place is forgotten. The sea map's notices (0x452F60, 0x46F340 on *0x6CC940) are the interface's; the
// alarm with the flag (0x459790 with 2: a storm or a fleeing ship taken, a pirate's two ships) takes the world's rand()
// and goes to the viewer (SaveGame::sea_alarm; 0x459790 itself, @fn in src/app/sea_sounds.hpp).
// @skip 0x452F60: (the sea map) a ship in sight forgotten: the interface's.
// @skip 0x46F340: (*0x6CC940, x, y) a place shown for a ship or storm in sight: the interface's.
void fn_50d2b0(SaveGame& save, uint16_t index, bool tell);

}  // namespace p3::data
