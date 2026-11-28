#pragma once

// The cheats of the developers' debug window (the game's CDebugWnd, which the game never opens: src/app/
// debug_window.hpp): its menu's handlers that change the world, as the game's. Each queues its operation as the
// window does (0x54AA70 on the real-time object 0x6DF2F0: SaveGame::queued_operations, run after) and writes what it
// writes directly. The window's town, ship and convoy are its [+0xC0], [+0xC2] and [+0xC4].

#include <cstdint>

#include "p3data/sailing.hpp"
#include "p3data/savegame.hpp"

namespace p3::data {

// The window's choices (its constructor 0x410480: town 0, no ship, no convoy).
struct DebugWindowState {
	uint16_t town = 0;         // [+0xC0] («aktueller Ort», 0x41A410)
	uint16_t ship = 0xFFFF;    // [+0xC2] («Schiff auswählen», 0x41A6E0)
	uint16_t convoy = 0xFFFF;  // [+0xC4] («Konvoi auswählen», 0x41A590)
};

// 0x41AD50 «Bürgermeister»: with the local player a merchant and the town one, {0x46, player, town, 0xCDCDCDCD,
// 0xBADEAFFE} (a mayor for the town: the player); out of a network game ([0x6DF2F0] & 0xC 0) the player's [+0x22]
// = 1000 at once.
void fn_41ad50(SaveGame& save, const DebugWindowState& w);

// 0x41AEB0 «Feuer»: in a town, its first building (its list [+0x764] by the records' [+0x4], below [+0x776]) of a
// type 0x15..0x1E: {0x7D, tick + 0xA, u16 0, u16 0x14, its x, its y, the town} (a fire there); none, nothing.
void fn_41aeb0(SaveGame& save, const DebugWindowState& w);

// 0x41AF90 «Pest»: in a town, {0x7C, four rand() & 0x1F + 0x31 (bytes), tick + 0x1E00, u16 0, u16 the town's [+0x2D4]
// / 40 (towards 0), u16 the day of the year + 1, the town} (the plague).
void fn_41af90(SaveGame& save, const DebugWindowState& w);

// 0x41B1A0 «Piratenangriff»: with a ship chosen, {0x82, u16 the ship, 0x2D, 0x50, u16 0xFFFF, 0, 1} (pirates for it).
void fn_41b1a0(SaveGame& save, const DebugWindowState& w);

// 0x41B230 «Belagerung»: {0x8E, the town modulo the towns, 0, 0x7F, 0} (a siege).
void fn_41b230(SaveGame& save, const DebugWindowState& w);

// 0x41B290 «NeueStadt»: {0xAF, 0, 0x9A7, 0x400, the lowest town number (0x6DE4B8) no town has, 0, the towns, 0} (a
// new town).
void fn_41b290(SaveGame& save);

// 0x41B310 «Biertransport»: {0x3A, from 0, to 6, the player, tell him 1, 20 (amount), 500 (price), (rand() & 0xFF) ·
// 40 / 255 + 40, / 5 (the ambush's loss), 3 (beer), 0x4B} (a cart convoy of beer).
void fn_41b310(SaveGame& save);

// The cheats that write directly.
// 0x41AE10 «gute Lebensqualitaet» / 0x41AE60 «miese Lebensqualität»: in a town, its four s16 [+0x300 + 2k] at least 60
// / at most −20.
void fn_41ae10(SaveGame& save, const DebugWindowState& w);
void fn_41ae60(SaveGame& save, const DebugWindowState& w);
// 0x41B090 «Neue Waffen» (no check of its own; its menu entry only with a town, 0x41B050): the town's six s32
// [+0x124 + 4k] at least 80000 and its u32 [+0x2BC] at least 1000.
void fn_41b090(SaveGame& save, const DebugWindowState& w);
// 0x41B0E0 «Schatzkarte»: the letter 0x45 to the local player: [+0x5] the town, [+0x8] 0, [+0xA] rand() & 0x1F, [+0xC]
// and [+0xE] a treasure spot (rand() & 0x7F, less 100 above 99; 0x66B0B0, as mail.cpp's treasure_spot), the spot's
// rand() first.
void fn_41b0e0(SaveGame& save, const DebugWindowState& w);
// 0x41B3D0 «Kapitän»: in a town, a new captain in its tavern (0x526A50 with 0).
void fn_41b3d0(SaveGame& save, const DebugWindowState& w);
// 0x41B420 «Werberbrief»: the letter 0x21 (a suitor) to the local player: [+0x5] rand() % the towns, [+0x8] rand() %
// the men's first names ([0x6DDB70]), [+0xA] rand() % the family names ([0x6DDB74]), [+0xC] (rand() % 6 + 3) · 1000,
// [+0xE] the day of the year + 14.
void fn_41b420(SaveGame& save);
// 0x41B520 «Eldermann-Anwärter»: with the local player a merchant, {0x46, player, his home town, 0xCDCDCDCD,
// 0xBADEAFFE} run at once (the executor, 0x535760), then his [+0x22] = 1000, [+0x37] = 0, his reputation in his home
// town (f32 [+0x120 + 12 · town]) + 50 and [+0x468] = 0xFFFFFFFF.
void fn_41b520(SaveGame& save);
// 0x41B5D0 «Eldermann»: with the local player a merchant, the Alderman [0x6DE52D] the player, his town [0x6DE52E] the
// player's home town and his [+0x37] | 1.
void fn_41b5d0(SaveGame& save);
// 0x41B660 «Geschenk»: a ship of the type 1 with the strength 0x50 given to the local player in the town (0x50E000).
void fn_41b660(SaveGame& save, const DebugWindowState& w);
// 0x41BAB0 «Hafen einfrieren»: in a town, its [+0x2C8] & 0x4000000 (its port frozen) switched.
void fn_41bab0(SaveGame& save, const DebugWindowState& w);
// 0x41BB00 «Nebel an/aus»: in a town, its [+0x9C4] & 1 (fog) switched.
void fn_41bb00(SaveGame& save, const DebugWindowState& w);

// The cheats that build or start again.
// 0x41BB80 «Mauer fertigstellen» (its entry only with a town): a town without wall pieces ([+0x766] past [+0x776])
// starts its wall, {0x23, 1 or 2 by the wall's level 0x5252F0 (0 or 1; another, nothing more), the town} run at once
// (the executor); then while its next piece [+0x766] is one of its records and changed, its stock [+0x50] | 0xFFFF,
// [+0x30] | 0x7FF, [+0x34] | 0x1FF (dwords) and {0x24, the town, the town, the piece's type not 0x36} run at once;
// then the records of its works' list ([+0x762] by [+0x4]) with [+0x6] at most 1.
void fn_41bb80(SaveGame& save, const DebugWindowState& w);
// 0x41BCE0 «Landhandel fertigstellen»: the town's road (the pairs 0x672BF8 by its number), the other town (below
// 0x28, found among the towns); in each, the window's town first, a site for the barn 0x27 (0x4F9C80 with the flag
// 1) from (the other town's index, 0), then where the first was found: found (x not 0xFF), the barn built (0x521900,
// owner 0xFF), [+0x76C] | 0x8000 and its works' first record's [+0x6] = 1. The 0 is a game bug: the y is a local the
// handler never sets (whatever the stack held; 0 here and in the oracle, ZEROED_FRAMES).
void fn_41bce0(SaveGame& save, const DebugWindowState& w);
// 0x41BE70 (the Missionen entries: 0x41BF70 the wedding 4, 0x41BF80 the burglar 0x16, 0x41BF90 the competitor 0xA,
// 0x41BFA0 the donation 7, 0x41BFB0 the map competition 0x15): the first event 0x1B of the queue whose mission
// [+0x10] is `mission`, copied with its variables, taken out (0x4F3564: unlinked, its variables freed, type 0xFFFF,
// at the head of the free ones) and made again 256 ticks on (0x4D8CF0) as the copy (its program kept) with a copy
// of its variables: the mission's script starts again.
// @fn 0x41BF70: «Hochzeitsfeier», 0x41BE70 with 4.
// @fn 0x41BF80: «Einbrecher», 0x41BE70 with 0x16.
// @fn 0x41BF90: «Konkurrenzkampf», 0x41BE70 with 0xA.
// @fn 0x41BFA0: «Spende», 0x41BE70 with 7.
// @fn 0x41BFB0: «Wettbewerb Karte», 0x41BE70 with 0x15.
// @fn 0x4F3564: (on the events' queue, a mission) the first event 0x1B of the mission out of the list, its variables
//   freed, the type 0xFFFF, at the head of the free ones; true if found (inside fn_41be70).
void fn_41be70(SaveGame& save, uint32_t mission);
// 0x41B6D0 «Automatischer Bau» (its entry only with a town): with an office in the town (its first, [+0x784]),
// for each business type from 20 down to 4 with the town's want u16 [+0x848 + 16 · type] above 250, {0x22, the
// office's owner, the town, x, y, the type, 0}: x and y the town's statue ([+0x800], [+0x801]) plus rand() & 0x1F each,
// moved by the office's 0x500F50 (rand() & 3), a site found (0x4F9C80 with the town's [+0x2C8] & 0x10) run at once.
// With one or more: houses of the types 0x15, 0x18 and 0x1B, as many as (n · 120, 240, 480 / 7) over their citizens
// (0x672A18: 80, 140, 280), rounded up, each with its materials added to the town's stock (the bricks [+0x50], timber
// [+0x30], tools [+0x34] and hemp [+0x48] of the house type, in units) and 0x51FAB0, and the queue run (0x546870:
// `sailing`'s run_queued_operations, or each operation alone without one). (The game's queue run there would also run
// the real-time codes waiting in it, an advance of the time among them: they depend on the frames, so not here.)
void fn_41b6d0(SaveGame& save, Sailing* sailing, const DebugWindowState& w);

// Whether the menu has the command on (its ON_UPDATE_COMMAND_UI handler; without one, on): out of a network game
// ([0x6DF2F0] & 0xC 0) the captain (0x41B3B0), the suitor's letter (0x41B400), the Alderman candidate (0x41B500) and the
// Alderman (0x41B5B0); and with the window's town one of the towns, too, the new weapons (0x41B050), the gift
// (0x41B620), the automatic building (0x41B690), the frozen port (0x41BA70) and the wall (0x41BB40). The network's
// restart, never (0x41B210).
// @fn 0x41B3B0: «Kapitän»'s menu entry: out of a network game.
// @fn 0x41B400: «Werberbrief»'s menu entry: out of a network game.
// @fn 0x41B500: «Eldermann-Anwärter»'s menu entry: out of a network game.
// @fn 0x41B5B0: «Eldermann»'s menu entry: out of a network game.
// @fn 0x41B050: «Neue Waffen»'s menu entry: out of a network game, with a town.
// @fn 0x41B620: «Geschenk»'s menu entry: out of a network game, with a town.
// @fn 0x41B690: «Automatischer Bau»'s menu entry: out of a network game, with a town.
// @fn 0x41BA70: «Hafen einfrieren»'s menu entry: out of a network game, with a town.
// @fn 0x41BB40: «Mauer fertigstellen»'s menu entry: with a town, out of a network game.
// @fn 0x41B210: «Netzwerkneustart»'s menu entry: always off.
bool debug_command_on(const SaveGame& save, uint16_t id, const DebugWindowState& w);

// @fn 0x41BFC0: «Ratsherren» (Einstellungen): a bare ret, nothing (the viewer does nothing either).
// @skip 0x41B220: «Netzwerkneustart» (a bare ret, its entry always off): left out of the viewer's menu.

}  // namespace p3::data
