#pragma once

// The game's water ripples drawn (p3data/ripples.hpp; the town view's and the battle view's): the game bends its back
// surface in place (0x59E8E0 from the view's drawing, 0x588A25), but SDL on the Vita can't read back a frame being
// drawn and has no subtracting blend. So the water (and what the game draws before the bend) goes into a texture of the
// screen's size, which is copied to the screen, and each moved pixel is drawn from it at its source, in runs along a
// row of the same offset and shade (no pixel read again after being bent, as the game's may be); then the shade: a
// darkening one multiplied, each byte times (water - shade) / water with the water's average colour (the game's
// subtraction for that colour), a brightening one added (a white pixel stretched over the run, its blend mode MOD or
// ADD; the moved pixels drawn without a colour, which SDL's software renderer would leave on the texture).

#include <SDL.h>

#include <cstdint>
#include <vector>

#include "p3data/ripples.hpp"

namespace p3::app {

class RippleBend {
public:
	explicit RippleBend(SDL_Renderer* renderer) : renderer_(renderer) {}
	~RippleBend();
	RippleBend(const RippleBend&) = delete;
	RippleBend& operator=(const RippleBend&) = delete;

	// The drawing goes into the texture (width × height, made once; cleared to black): false if it can't (the drawing
	// stays on the screen, unbent).
	bool begin(int width, int height);
	// Back to what was drawn into before begin(): the texture copied, then the bent pixels of the view's rectangle
	// [left, right) × [top, bottom) drawn from it; `water` the water's average colour (an RGBA32 word: R in the low
	// byte).
	void end(const p3::data::RippleMap& map, uint32_t water, int left, int top, int right, int bottom);

private:
	SDL_Texture* white();
	bool software();

	SDL_Renderer* renderer_;
	SDL_Texture* layer_ = nullptr;
	int width_ = 0;
	int height_ = 0;
	SDL_Texture* screen_ = nullptr;  // What was drawn into before begin().
	SDL_Texture* white_ = nullptr;
	int software_ = -1;  // Whether the renderer is SDL's software one (-1 not asked yet).
	std::vector<SDL_Vertex> copy_;
	std::vector<int> copy_index_;
	std::vector<SDL_Vertex> dark_;
	std::vector<int> dark_index_;
	std::vector<SDL_Vertex> add_;
	std::vector<int> add_index_;
	// The white pixel's runs (dark_ multiplied or add_ added): geometry, or with SDL's software renderer (which neither
	// multiplies nor adds textured triangles) one copy each.
	void shade(std::vector<SDL_Vertex>& v, std::vector<int>& index, SDL_BlendMode mode);
};

}  // namespace p3::app
