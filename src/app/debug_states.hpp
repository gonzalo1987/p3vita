#pragma once

// Debugging states for the viewer (--debug-state): they put the player where
// the saves never are, to see and screenshot each step of the path to
// Alderman, as the scenarios `jugador` and `candidato` of
// tools/oracle/retouch.py do in the emulator.

#include <string>

#include "p3data/savegame.hpp"

namespace p3::app {

// Comma-separated states (see kDebugStatesHelp), applied to the loaded save
// in order. False and `error` for an unknown one.
bool apply_debug_states(p3::data::SaveGame& save, const std::string& states, std::string& error);

extern const char kDebugStatesHelp[];

// weak-towers: a town battle's towers with less strength each (from the first's smoke alone to the fourth's
// middling fire, 0x6018DB), when the viewer opens its screen. Only for the eyes.
void weaken_towers(p3::data::SaveGame& save, size_t battle);

// nest-fire: a nest's battle's first standing tower falls 30 ticks on (the event 0x25), when the viewer opens the
// battle's screen (the nest's pool has its cells then). Only for the eyes. False without a nest or a tower.
bool nest_tower_fire(p3::data::SaveGame& save, size_t battle);

// nest-attack: while the player's first ship sails and no battle at the first pirate's nest has started, the
// nest's place is moved to the ship (each frame); false once there is nothing more to do.
bool follow_nest_attack(p3::data::SaveGame& save);

// sea-target: each frame, the player's first ship turned pirate half a day after it sails, then the ships in its sight
// printed when they (or its target) change; false once there is nothing more to follow.
bool follow_sea_target(p3::data::SaveGame& save);

// sea-weather: once its storm, calm and iceberg are made (the first tick), as though a ship of the player had seen
// them (the sea map shows them for two days); false once done.
bool follow_sea_weather(p3::data::SaveGame& save);

}  // namespace p3::app
