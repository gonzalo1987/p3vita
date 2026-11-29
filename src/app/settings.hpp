#pragma once

#include <string>

#include "p3data/new_game.hpp"

namespace p3::app {

// The viewer's settings, kept in a small text file with one «key = value» per
// line. A missing file or an unknown value leaves the default.
struct AppSettings {
	// p3::data::set_fix_game_bugs (p3data/game_fixes.hpp): the fixes to the
	// original game's bugs. On by default; off, the game behaves like the
	// original, bugs included.
	bool fix_game_bugs = true;
	// The language of the game's texts and data: Spanish (by default: the
	// Spanish archive p2arch0_spa.cpr mounted on the English one, and the
	// Spanish Patrician3.exe) or English (the English archive alone and the
	// English exe).
	bool spanish = true;
	// The game's options' «Tooltips» (P2.CFG [OPTIONS] TOOLTIPS): the buttons' tooltips under a finger held on them.
	bool tooltips = true;
	// The game's options' «Music volume» and «Sound volume» (P2.CFG [OPTIONS] LSMUSIK and LSSOUND, 0..127; their
	// defaults without P2.CFG, 0x45CF8A: 80 % of options.ini's [SCREEN0] «Musik» 60, and 80) and «Invert stereo»
	// (SWAPSPEAKER: the sound effects' left and right swapped).
	int music_volume = 48;
	int sound_volume = 80;
	bool swap_stereo = false;
	// «Videos» volume and «Event videos» (P2.CFG LSVIDEO, 80 without it, and VIDEOS, on without it: 0x45CFF2..0x45D04C):
	// the event videos' music's level, and whether the event videos' window plays its videos.
	int video_volume = 80;
	bool event_videos = true;
	// «Details», «Weather effects» and «Convoy ships» (P2.CFG DETAILS 0..3, WEATHER 0..3 and ORLOGONLY 0..1: the game's
	// file's 3, 3 and 1; p3data/game_options.hpp says what each changes).
	int details = 3;
	int weather = 3;
	int orlogonly = 1;
	// «Water ripples» (the viewer's own): the town's and the battles' ripples the simple way (cheaper, by eye:
	// simple_ripples.hpp) instead of the game's bend (p3data/ripples.hpp). Both only with DETAILS from 2.
	bool simple_ripples = false;
	// The new game window's last choices (the game keeps them in P2.CFG
	// [SPIELEINST], new_game.hpp), with the game's defaults; read back with
	// P2.CFG's limits (clamp_new_game_choices).
	p3::data::NewGameChoices new_game;
};

// ux0:data/p3vita/p3vita-settings.txt on the Vita; on the PC, in the data
// folder given on the command line, or else in the current folder.
std::string settings_path(const char* data_dir);
// The folder of the settings file (with its final '/', or empty for the
// current folder): the viewer keeps its own files there.
std::string data_folder(const char* data_dir);
AppSettings load_settings(const std::string& path);
bool save_settings(const std::string& path, const AppSettings& settings);

}  // namespace p3::app
