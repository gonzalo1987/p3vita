#pragma once

// The water's ripples the simple way (the viewer's own, by eye; the options screen's «Water ripples: simple», cheaper
// than the game's bend, p3data/ripples.hpp): a field of a cell each kCell pixels over the view and a margin, moved
// with the camera, spreading the classic way at a steady pace, drawn as light and shade on the crests (a small
// texture stretched over the view), only on the water when told where it is. The battle view's (its drops at the
// ships' bows and where they sink) and the town view's with that option (at its port's ships' ripple points).

#include <SDL.h>

#include <cstdint>
#include <functional>
#include <vector>

namespace p3::app {

class SimpleRipples {
public:
	static constexpr int kCell = 4;
	static constexpr int kMargin = 8;  // Cells beyond the view each way.
	static constexpr uint32_t kStepMs = 30;
	static constexpr int kBowDrop = 900;  // (By eye: the game's map is of bytes, a drop 0xFF.)
	static constexpr int kSinkDrop = 2400;

	explicit SimpleRipples(SDL_Renderer* renderer) : renderer_(renderer) {}
	~SimpleRipples();
	SimpleRipples(const SimpleRipples&) = delete;
	SimpleRipples& operator=(const SimpleRipples&) = delete;

	// Everything gone (another battle or town).
	void reset();
	// A drop at the area's pixel (x, y) (the town's pixels; a battle's area's screen pixels): `strength` more there,
	// unless it is outside the field or on the land.
	void drop(int x, int y, int strength);
	// The field put where the camera is (its size the view's; what leaves it is lost), the water found again where it
	// moved (`water` the area's pixel's, none: everywhere), then its steps due since the last, at most 4.
	void step(int camera_x, int camera_y, int view_width, int view_height, uint32_t now,
		const std::function<bool(int x, int y)>& water);
	// The light on a crest's near side towards the light (up and left), the shade on its far one, over the view whose
	// top is `top` on the screen.
	void draw(int camera_x, int camera_y, int top);

private:
	SDL_Renderer* renderer_;
	int w_ = 0;
	int h_ = 0;
	int x_ = 0;  // The field's first cell (the area's pixels / kCell).
	int y_ = 0;
	std::vector<int16_t> now_;
	std::vector<int16_t> last_;
	std::vector<uint8_t> water_;  // 1 where the field may move (the water).
	std::vector<uint32_t> pixels_;
	SDL_Texture* texture_ = nullptr;
	uint32_t time_ = 0;
	bool masked_ = false;  // water_ made for the field's place.
};

}  // namespace p3::app
