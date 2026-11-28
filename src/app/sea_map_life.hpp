#pragma once

// The sea map's animations (the game's sea map window *0x6CBDD8: its loading 0x44A2E0, its frame 0x44DCE0 with the
// animals 0x458050 and the weather 0x459380, its paint 0x44AB70): the weather's objects of the world's 16 slots (the
// storms with their shadow, the calms, the icebergs), drawn where the game draws them. They only draw: nothing goes
// back to the world. The game's random numbers here are the world's rand() (0x639C03); the viewer's are its own.

#include <SDL.h>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace p3::data {
class CprArchive;
struct SaveGame;
}  // namespace p3::data

namespace p3::app {

class SeaSounds;

class SeaMapLife {
public:
	// The pictures of the weather (scrollmaps.ini's [Wetter]: SturmID, EisbergID, FlauteID, SturmschattenID; their
	// [TEXn] of textures.ini), as the game's loading reads them (0x44A410..0x44A4B5).
	SeaMapLife(SDL_Renderer* renderer, const p3::data::CprArchive& archive);
	~SeaMapLife();
	SeaMapLife(const SeaMapLife&) = delete;
	SeaMapLife& operator=(const SeaMapLife&) = delete;

	// The sea map's frame (0x44DCE0) for the view at (camera_x, camera_y) of `width` × `height` map pixels (the window,
	// its top 0 in the viewer), `now` in milliseconds: the weather's slots read (0x459380, each asking for its sound
	// through `sounds` when not null), then stepped as the paint steps them (0x44B630, 0x44B970).
	void frame(const p3::data::SaveGame& save, SeaSounds* sounds, int camera_x, int camera_y, int width, int height,
		uint32_t now);
	// The paint's icebergs (0x44B630's drawing: under the ships).
	void draw_icebergs(int camera_x, int camera_y, int width, int height) const;
	// The paint's storms and calms (0x44B970's drawing: over everything on the map).
	void draw_storms(int camera_x, int camera_y, int width, int height) const;

private:
	// A picture of textures.ini: its texture and its frames (OffsetNSize).
	struct Picture {
		SDL_Texture* texture = nullptr;
		std::vector<SDL_Rect> frames;
	};
	bool load_picture(int tex, Picture& picture);
	// One weather object's drawing (0x44B630, 0x44B970 after the stepping): slot `n`'s frame centred on its place,
	// a storm first with its shadow.
	void draw_slot(int n, int camera_x, int camera_y, int width, int height) const;
	// The game's rand() (0x639C03) from the viewer's own generator (the CRT's recipe).
	int rand15();

	SDL_Renderer* renderer_;
	const p3::data::CprArchive& archive_;
	std::string textures_ini_;
	Picture storm_;  // SturmID (30003)
	Picture calm_;  // FlauteID (30000)
	Picture iceberg_;  // EisbergID (30002)
	Picture shadow_;  // SturmschattenID (30001): [+0xD4]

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
};

}  // namespace p3::app
