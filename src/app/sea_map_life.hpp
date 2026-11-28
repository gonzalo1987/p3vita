#pragma once

// The sea map's animations (the game's sea map window *0x6CBDD8: its loading 0x44A2E0, its showing 0x44F680, its
// frame 0x44DCE0 with the animals 0x458050 and the weather 0x459380, its paint 0x44AB70): the weather's objects of
// the world's 16 slots (the storms with their shadow, the calms, the icebergs) and the animals and the waves of
// scrollmaps.ini's [ANIMn] (the whales, the glints, the fish, the waves, the gull, the roebucks), drawn where the game
// draws them. They only draw: nothing goes back to the world. The game's random numbers here are the world's rand()
// (0x639C03); the viewer's are its own.
//
// Places are the map's pixels. The game keeps most of them as the screen's y with the window's top added, which
// cancels out; the gull's and the roebucks' are kept without it, so on the map they are the window's top higher
// (kWindowTop, the top bar's height).

#include <SDL.h>

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "p3data/navigation.hpp"

namespace p3::data {
class CprArchive;
struct SaveGame;
}  // namespace p3::data

namespace p3::app {

class SeaSounds;

class SeaMapLife {
public:
	// The pictures of the weather (scrollmaps.ini's [Wetter]: SturmID, EisbergID, FlauteID, SturmschattenID; their
	// [TEXn] of textures.ini, 0x44A410..0x44A4B5) and the animations of 0x44A6C4..0x44A9CB with their pictures.
	SeaMapLife(SDL_Renderer* renderer, const p3::data::CprArchive& archive);
	~SeaMapLife();
	SeaMapLife(const SeaMapLife&) = delete;
	SeaMapLife& operator=(const SeaMapLife&) = delete;

	// The sea map shown (0x44F680): the gull set off.
	void shown(uint32_t now);
	// The sea map's frame (0x44DCE0) for the view at (camera_x, camera_y) of `width` × `height` map pixels, `now` in
	// milliseconds, `chosen` ships chosen: the ships in view (0x4516B0, each asking for its sound through `sounds` when
	// not null), the animals (0x458050; `nav` for the glints' water), the weather's slots (0x459380, their sounds) and
	// their stepping (the paint's, 0x44B630, 0x44B970), the arrows (0x44F000.., ships_frame).
	void frame(const p3::data::SaveGame& save, const p3::data::NavData* nav, SeaSounds* sounds, int camera_x,
		int camera_y, int width, int height, size_t chosen, uint32_t now);
	// The ships in view of the last frame (0x4516B0's list [+0x28A4], by their y): those the paint draws.
	const std::vector<uint16_t>& ships() const { return ships_; }
	// The paint's first animations, right over the map (0x44AB70: the 10 glints and the 3 waves), at the last frame's
	// time (as the draws below).
	void draw_under(int camera_x, int camera_y);
	// The paint's routes of the ships chosen (0x44B330, after the waves; `chosen` 0x4885A0's selection).
	void draw_routes(const p3::data::SaveGame& save, const std::vector<uint16_t>& chosen, int camera_x, int camera_y);
	// The paint's icebergs (0x44B630's drawing: under the ships).
	void draw_icebergs(int camera_x, int camera_y, int width, int height) const;
	// The paint's animals over the ships (0x44AB70: the 2 whales, the 4 fish, the gull, the 2 roebucks).
	void draw_animals(int camera_x, int camera_y);
	// The paint's storms and calms (0x44B970's drawing: over everything on the map).
	void draw_storms(int camera_x, int camera_y, int width, int height) const;
	// The ships the sea map draws and hears in the view (0x4516B0's list, by their y): the local player's sailing ships
	// (or their convoys' guides) and those in their sight.
	static std::vector<uint16_t> view_ships(const p3::data::SaveGame& save, const SDL_Rect& view,
		std::vector<uint16_t>* found = nullptr);

	// The frame's part for the ships' arrows (0x44F000..0x44F0A7, 0x44F243..0x44F42B): the chosen ships' bob and the
	// target's flash, `chosen` the ships chosen now.
	void ships_frame(size_t chosen, uint32_t now);
	// A target taken (0x4501B8, with the operation 0x0E): its arrow flashes once.
	void flash(uint16_t ship) { flash_ship_ = ship; }
	// The arrow (Pfeil01.bmp, TEX30039; nullptr if missing), the bob ([+0x2B0C]) and the flashing ship ([+0x2B14]:
	// none past the ships' count) with its alpha ([+0x2B1C]).
	SDL_Texture* arrow(SDL_Rect& frame);
	int bob() const { return bob_; }
	// A frame of a picture of textures.ini (loaded the first time), or nullptr.
	SDL_Texture* tex_frame(int tex, int frame, SDL_Rect& rect);

	// @fn 0x452F60: a ship dropped from a ship's sight (the engine's SaveGame::take_sea_lost, 0x50D2B0): in a game
	// not hotseat (the settings' mode [+0xD] not 0; and not on the network's screen) and not in the list yet, added
	// with the alpha 0xFF ([+0x28AC]) and the world's tick ([+0x28B0]). 0x4530B0 draws them fading out.
	void lose(const p3::data::SaveGame& save, uint16_t ship);
	struct Fading {
		uint16_t ship = 0;  // [+0x28A8]
		int32_t alpha = 0xFF;  // [+0x28AC]
		uint32_t tick = 0;  // [+0x28B0]
	};
	std::vector<Fading>& fading() { return fading_; }

	// The sea minimap (the game's minimap window *0x6CC940, 260 × 227 for the 2400 × 1800 map: its points the map's
	// divided by 9.23077 and 7.92952, 0x66EA90, 0x66EA98).
	struct MinimapFlash {
		int16_t x = 0;  // the minimap's pixels
		int16_t y = 0;
		mutable int32_t alpha = -10;  // [+0x4]: the grey level, less 10 each paint
		bool on = false;  // [+0x8]
	};
	// @fn 0x46E3D0 (the minimap's frame, each frame it shows): the chosen ships' pulse ([+0xDC], its step [+0xDD] 30
	// each 35 ms, bouncing between 0 and 255), the towns' flashes out once below 0 and a new one where a ship of the
	// player has come into port ([+0xD4]: the towns with one docked, the state under 4), the alarms' flashes out below 0
	// (0x46F4C0). (Its lists of ships, 0x46EDF0, are made when it is drawn; the town under the mouse, [+0xDF], has no
	// touch; the rest marks rectangles to redraw.)
	void minimap_frame(const p3::data::SaveGame& save, uint32_t now);
	// @fn 0x46F340 (from the engine's 0x50D2B0 with an alarm, the viewer's take_sea_alarms): a flash at the map's point
	// (x, y), not twice at the same minimap point.
	void minimap_alarm(int x, int y);
	const std::vector<MinimapFlash>& minimap_towns() const { return minimap_towns_; }
	const std::vector<MinimapFlash>& minimap_alarms() const { return minimap_alarms_; }
	const std::vector<uint8_t>& minimap_docked() const { return minimap_docked_; }
	uint8_t minimap_pulse() const { return minimap_pulse_; }
	uint16_t flash_ship() const { return flash_ship_; }
	uint8_t flash_alpha() const { return flash_alpha_; }

private:
	// A picture of textures.ini: its texture and its frames (OffsetNSize).
	struct Picture {
		SDL_Texture* texture = nullptr;
		std::vector<SDL_Rect> frames;
	};
	bool load_picture(int tex, Picture& picture);
	const Picture* picture(int tex);

	// An [ANIMn] of scrollmaps.ini (0x4ACF90): its frames (a picture's frame each, at an offset) and its [TIMERn]'s
	// times (0x4C6390: an entry 0, then Count of Times; its total the last), its size (vtable +0x44, +0x48).
	struct AnimFrame {
		const Picture* picture = nullptr;
		int frame = 0;
		int dx = 0;
		int dy = 0;
	};
	struct AnimDef {
		std::vector<AnimFrame> frames;
		std::vector<float> times;
		int w = 0;
		int h = 0;
	};
	// One animation object (vtable 0x6702F0): its timer's state (+0xA8: 0x4C60D0 starts it, 0x4C5E50 ends it) and its
	// place (+0x14, +0x18: the frame's left top, here in the map).
	struct Anim {
		const AnimDef* def = nullptr;
		bool running = false;  // The timer's +0x20 (0x4AD900).
		bool loop = false;  // +0x21
		uint32_t start = 0;  // +0x14
		int x = 0;
		int y = 0;
		SDL_Rect rect() const { return {x, y, def ? def->w : 0, def ? def->h : 0}; }
	};
	void load_anim(const std::string& scrollmaps, int n, AnimDef& def);
	// 0x4AD8D0(run, loop).
	static void start(Anim& a, bool loop, uint32_t now);
	// 0x4AD540 → 0x4C6000 → 0x4C5E50 and 0x4AD680: the frame shown now (an animation past its end, not looping, stops
	// here and shows its last), drawn.
	void draw_anim(Anim& a, int camera_x, int camera_y, uint32_t now);

	// One weather object's drawing (0x44B630, 0x44B970 after the stepping): slot `n`'s frame centred on its place,
	// a storm first with its shadow.
	void draw_slot(int n, int camera_x, int camera_y, int width, int height) const;
	// 0x458050's parts.
	void step_animals(const p3::data::SaveGame& save, const p3::data::NavData* nav, const SDL_Rect& view, uint32_t now);
	void step_weather(const p3::data::SaveGame& save, SeaSounds* sounds, const SDL_Rect& view, uint32_t now);
	// The game's rand() (0x639C03) from the viewer's own generator (the CRT's recipe), and rand() / 32768 (0x66CB34).
	int rand15();
	float chance() { return float(rand15()) / 32768.0f; }

	SDL_Renderer* renderer_;
	const p3::data::CprArchive& archive_;
	std::string textures_ini_;
	std::map<int, Picture> pictures_;  // By their [TEXn].
	Picture storm_;  // SturmID (30003)
	Picture calm_;  // FlauteID (30000)
	Picture iceberg_;  // EisbergID (30002)
	Picture shadow_;  // SturmschattenID (30001): [+0xD4]

	// The animations (0x44A6C4..0x44A9CB, each [ANIMn] loaded once and copied, 0x4ADA30).
	AnimDef whale_def_, glint_def_, wave_def_, roebuck_defs_[2], floe_def_;
	std::array<AnimDef, 4> fish_defs_;  // [ANIM3..6]: right down to left up, left up to right down, left down to
										// right up, right up to left down
	std::array<AnimDef, 8> gull_defs_;  // [ANIM8..15]: the 8 ways, up-right first, clockwise
	std::array<Anim, 2> whales_;  // +0xD8, +0x1B0
	std::array<Anim, 10> glints_;  // +0x288 + 0xD8 k
	std::array<Anim, 4> fish_;  // +0xAF8 ..
	std::array<Anim, 3> waves_;  // +0xE58 ..
	std::array<Anim, 8> gulls_;  // +0x10E0 ..
	std::array<Anim, 2> roebucks_;  // +0x17A0, +0x1878
	std::array<Anim, 3> floes_;  // +0x1A28 + 0xD8 k: the ice floes
	float gull_x_ = 0.0f;  // [+0x29CC]
	float gull_y_ = 0.0f;  // [+0x29D0]
	uint32_t gull_turn_at_ = 0;  // [+0x2910]

	// The 16 slots' drawing state, the window's [+0x29E8..+0x2AFB] (0x4496A6: all 0, the kinds 0xFF).
	struct Slot {
		uint32_t turn_at = 0;  // [+0x29E8 + 4n]: when the way is drawn again
		uint32_t step_at = 0;  // [+0x2A28 + 4n]: when the frame steps
		uint8_t frames = 0;  // [+0x2A68 + n]
		uint8_t frame = 0;  // [+0x2A78 + n]
		uint8_t kind = 0xFF;  // [+0x2A88 + n]: 0xFF none (each frame)
		uint8_t step = 0;  // [+0x2A98 + n]: milliseconds a frame
		uint8_t forward = 0;  // [+0x2AA8 + n]: the way
		int16_t x = 0;  // [+0x2AB8 + 4n]
		int16_t y = 0;  // [+0x2ABA + 4n]: a storm's 30 higher
	};
	std::array<Slot, 16> slots_{};
	uint32_t seed_ = 1;
	uint32_t now_ = 0;  // The last frame's time: the paint's (0x6DCCF0).
	std::vector<uint16_t> ships_;  // [+0x28A4] ([+0x2908] of them)
	std::vector<Fading> fading_;  // [+0x2924] of them
	// The routes' copies by ship ([+0xA4], [+0x2D18] of them: made by the paint, freed by 0x44F940), each with the
	// route it was made from.
	struct RouteCopy {
		std::shared_ptr<const std::vector<p3::data::MapPoint>> from;
		std::vector<p3::data::MapPoint> points;
	};
	std::vector<RouteCopy> route_copies_;
	int32_t route_budget_ = 0;  // 0x6CBDDC
	std::vector<MinimapFlash> minimap_towns_;  // [+0xC0]: each town's point (its symbol's, 0x46D076) and flash
	std::vector<MinimapFlash> minimap_alarms_;  // [+0xC4] ([+0xC8] of them)
	std::vector<uint8_t> minimap_docked_;  // [+0xD4]
	bool minimap_started_ = false;  // [+0xD4] made at the window's showing (0x46F1B0), with no flash
	uint8_t minimap_pulse_ = 0;  // [+0xDC]
	int8_t minimap_pulse_step_ = 0x1E;  // [+0xDD] (0x46D287)
	uint32_t minimap_pulse_at_ = 0;  // [+0xD8]
	// The arrows' state (0x4496C9..0x4496E1: the bob 10, the flash's step 30, its alpha 0).
	int bob_height_ = 10;  // [+0x2B08]: [Navmap0] WippHoehe
	int bob_wait_ = 50;  // [+0x2B0A]: [Navmap0] WippGeschwindigkeit, ms
	int bob_ = 10;  // [+0x2B0C]
	uint32_t bob_at_ = 0;  // [+0x2B10]
	bool bob_down_ = false;  // [+0x2B2A]
	uint16_t flash_ship_ = 0xFFFF;  // [+0x2B14]
	uint32_t flash_at_ = 0;  // [+0x2B18]
	uint8_t flash_alpha_ = 0;  // [+0x2B1C]
	int8_t flash_step_ = 0x1E;  // [+0x2B1D]
};

}  // namespace p3::app
