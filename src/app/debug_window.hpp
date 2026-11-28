#pragma once

// The developers' debug window: the game's CDebugWnd («Patrizier 2 Debug Window», an MFC window left in the exe from
// Patrizier 2 that nothing creates: its constructor 0x410480 and its Create 0x4105D0 have no callers, so the game never
// shows it; docs/roadmap.md, section 3). Its menu is the resource 0x85 (German); each command's handler is in the
// window's message map (0x66B3E8..0x66BB38): the pages (Ansicht) set the page its OnPaint (0x4106C0) draws, the
// settings (Einstellungen) choose the window's town, ship and convoy ([+0xC0], [+0xC2], [+0xC4]) or are cheats. The
// viewer opens it hidden: L and R held and Start, five taps on the top bar's date, F12 on the PC.

#include <cstdint>
#include <string>
#include <vector>

namespace p3::app {

struct DebugEntry {
	uint16_t id;     // The menu command (0x8006...), as the resource has it.
	uint32_t handler;  // Its ON_COMMAND handler in the message map (0: none in the window).
	const char* de;  // The game's own label (the resource 0x85).
	const char* es;
	const char* en;
};

struct DebugGroup {
	const char* de;
	const char* es;
	const char* en;
	std::vector<DebugEntry> entries;
};

// The menu's groups in its order (?, Ansicht, Einstellungen, Missionen). Simplified at the user's word (2026-11-28):
// Ansicht's pages are the viewer's own, useful facts in its language (not the game's German ones), and the entries
// without a use here (the network's, Datei; the merchants' list; the office's automatic trade; the game's pages of
// raw tables) are left out.
const std::vector<DebugGroup>& debug_groups();

// The commands the viewer does already (the others are listed, dimmed).
bool debug_entry_done(uint16_t id);

// The game's functions of the window that the viewer doesn't reproduce (the window is the viewer's own: DebugWindowUi
// in main.cpp; its cheats are debug_cheats.hpp's):
// @skip 0x4103D0: CDebugWnd's CreateObject (MFC): the viewer's window instead.
// @skip 0x410470: CDebugWnd's GetRuntimeClass (MFC).
// @skip 0x410480: CDebugWnd's constructor (its town 0, no ship, no convoy, page 0): the viewer's DebugWindowUi.
// @skip 0x4104D0: CDebugWnd's destructor.
// @skip 0x410560: CDebugWnd's WM_NCHITTEST.
// @skip 0x410590: CDebugWnd's WM_TIMER (redraws).
// @skip 0x4105D0: CDebugWnd's Create (the caption, the menu 0x85): nothing calls it in the game.
// @skip 0x41A990: CDebugWnd's WM_KEYDOWN: the viewer's pad, touch and keys instead.
// @skip 0x4106C0: CDebugWnd's OnPaint (its 29 pages by [+0xC6]): the viewer's own pages (main.cpp's debug_page).
// The pages it draws, replaced at the user's word (2026-11-28) by the viewer's simple ones of useful facts:
// @skip 0x410B40: the pages' head (the player, the town, the ship).
// @skip 0x4110D0: the chosen convoy's lines.
// @skip 0x411310: the chosen ship's lines.
// @skip 0x4115D0: the page 0, the town's wares.
// @skip 0x411940: the page 8, the town's wares in kg.
// @skip 0x412140: the page 1, the town's buildings.
// @skip 0x4127F0: the page 0x18, the buildings under construction.
// @skip 0x412AA0: the page 2, the merchant's buildings.
// @skip 0x412FA0: the page 3, the wares in the merchant's office.
// @skip 0x413390: the page 0x19, the travel times.
// @skip 0x413560: the page 0x1A, the letters.
// @skip 0x413730: the page 0x1B, the businesses' check.
// @skip 0x413BE0: the page 0x1C, the councillors.
// @skip 0x414210: the page 0xF, the ship watch.
// @skip 0x414E50: the page 7, the overview.
// @skip 0x415700: the page 4, the world's inhabitants.
// @skip 0x416040: the page 5, the world's trade amounts.
// @skip 0x416310: the page 6, the world's balancing amounts.
// @skip 0x416600: the pages 0xB and 0xC.
// @skip 0x4173E0: the page 0x10, the building sites.
// @skip 0x417790: the page 0xE.
// @skip 0x417940: the page 0xA.
// @skip 0x417BF0: the page 9, Daniel's table.
// @skip 0x418120: the page 0xD.
// @skip 0x4184A0: the page 0x11.
// @skip 0x4185C0: the page 0x12, the events.
// @skip 0x418990: the page 0x13, the pirates.
// @skip 0x419280: the page 0x14, my reputation.
// @skip 0x419630: the page 0x15, the convoys.
// @skip 0x4198F0: the page 0x16, the scarce wares.
// @skip 0x419EB0: the page 0x17, the town's treasury.
// The Ansicht commands, each the page [+0xC6] to draw: the viewer opens its own pages (debug_page) instead.
// @skip 0x413ED0: «Waren der Stadt» (page 0).
// @skip 0x413EF0: «Gebäude der Stadt» (page 1).
// @skip 0x413F10: «Gebäude des Händlers» (page 2).
// @skip 0x413F30: «Waren im Händlerkontor» (page 3).
// @skip 0x413F50: «Welt-Einwohner» (page 4).
// @skip 0x413F70: «Welt-Handelsmengen» (page 5).
// @skip 0x413F90: «Welt-Ausgleichsmengen» (page 6).
// @skip 0x413FB0: «Übersicht» (page 7).
// @skip 0x413FD0: «Waren der Stadt in kg» (page 8).
// @skip 0x413FF0: «Daniels Tabelle» (page 9).
// @skip 0x414010: «Weiter» (the pages 0xA on).
// @skip 0x414050: «Schiffsbeobachtung» (page 0xF).
// @skip 0x4140B0: «Schiffsbeobachtung»'s menu entry (with ships).
// @skip 0x414070: «Bauplätze» (page 0x10).
// @skip 0x414090: «Ereignisse» (page 0x12).
// @skip 0x4140D0: «Piraten» (page 0x13).
// @skip 0x4140F0: «mein Ansehen» (page 0x14).
// @skip 0x414110: «Konvois» (page 0x15).
// @skip 0x414130: «Mangelwaren» (page 0x16).
// @skip 0x414150: «Stadtkasse» (page 0x17).
// @skip 0x414170: «Gebäude im Bau» (page 0x18).
// @skip 0x414190: «Reisedauer» (page 0x19).
// @skip 0x4141B0: «Briefe» (page 0x1A).
// @skip 0x4141D0: «Betriebecheck» (page 0x1B).
// @skip 0x4141F0: «Ratsherren» (page 0x1C).
// The settings' dialogs: the viewer's own lists and speeds instead (the choice made as the game's: a ship forgets
// the convoy and a convoy the ship).
// @skip 0x41A410: «aktueller Ort», its town's dialog 0x49CF50 into [+0xC0]: the viewer's towns' list.
// @skip 0x49CF50: the town's dialog.
// @skip 0x41A6E0: «Schiff auswählen», the dialog 0x420400 (mode 0) into [+0xC2]: the viewer's list of the player's
//   ships.
// @skip 0x41A590: «Konvoi auswählen», the dialog 0x420400 (mode 2) into [+0xC4]: the viewer's list of his convoys.
// @skip 0x420400: the ship or convoy dialog.
// @skip 0x41A650: «Schiff auswählen»'s menu entry (a ship of the player in a state below 4 or 0xF): always on here.
// @skip 0x41A550: «Konvoi auswählen»'s menu entry ([0x6DD88C] a convoy): always on here.
// @skip 0x41A4E0: «Zeitablauf», the dialog 0x4201F0 (0x8E) with *0x6DFC0C: the viewer's speeds.
// @skip 0x4201F0: the time flow's dialog.
// @skip 0x420260: its «Pause», the real-time code 0xCA: the viewer's slowed down speed.
// @skip 0x4202A0: its «Normal», the real-time code 0xC8 with 0 and its «Autosave»: the viewer's normal speed.
// @skip 0x420300: its «Vorlauf», the real-time code 0xC8 with 1: the viewer's fast forward.
// The ? menu:
// @skip 0x41A7C0: «Gegnerinfo», the dialog 0x41F190: the viewer's own page of the opponents.
// @skip 0x41F190: the opponents' dialog.
// @skip 0x41A7A0: «Gegnerinfo»'s menu entry (merchants in the game): always on here.
// @skip 0x41A2A0: «Kontor autohandel», the office's automatic trade dialog 0x41E940: left out (the office's
//   administrator in the viewer has it).
// @skip 0x41E940: the office's automatic trade dialog.
// @skip 0x41A200: «Kontor autohandel»'s menu entry (an office of the player in the town).
// @skip 0x41ADE0: the entry 0x8037's (a town chosen): not in the menu.

}  // namespace p3::app
