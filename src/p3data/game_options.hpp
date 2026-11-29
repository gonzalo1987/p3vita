#pragma once

namespace p3::data {

// The game's display options (its options screen *0x6CBDF0, kept in P2.CFG [OPTIONS]; read by 0x45CE70 with these
// limits): DETAILS [+0x16C] 0..3 (the view's switches by the table 0x66DE94, 0x599E10; the effects' detail
// *0x6C4010 from 2), WEATHER [+0x190] 0..3 (the weather from 2, [view+0xC329]; at once below 3; the fog banks at 3;
// the snow from 1) and ORLOGONLY [+0x18C] 0..1 (of a convoy in a port only its leader). The game's own P2.CFG has
// 3, 3 and 1: the defaults (what every tool that compares p3vita with the game gets); the viewer sets them from its
// settings (its options screen's rows).
struct GameOptions {
	int details = 3;
	int weather = 3;
	int orlogonly = 1;
	// The viewer's own (not P2.CFG's; its options screen's «Water ripples»): the water's ripples the simple way, by
	// eye (app/simple_ripples.hpp), instead of the game's (p3data/ripples.hpp).
	bool simple_ripples = false;
};

const GameOptions& game_options();
void set_game_options(const GameOptions& options);

}  // namespace p3::data
