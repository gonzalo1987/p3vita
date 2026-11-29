#include "p3data/game_options.hpp"

#include <algorithm>

namespace p3::data {

namespace {
GameOptions g_options;
}  // namespace

const GameOptions& game_options() {
	return g_options;
}

void set_game_options(const GameOptions& options) {
	// (0x45CF7E.., 0x45D0EC.., 0x45D112..: each held to its limits as the game reads them.)
	g_options.details = std::clamp(options.details, 0, 3);
	g_options.weather = std::clamp(options.weather, 0, 3);
	g_options.orlogonly = std::clamp(options.orlogonly, 0, 1);
	g_options.simple_ripples = options.simple_ripples;
}

}  // namespace p3::data
