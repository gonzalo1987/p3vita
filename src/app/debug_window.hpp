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

}  // namespace p3::app
