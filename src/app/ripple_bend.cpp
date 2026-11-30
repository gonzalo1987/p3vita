#include "ripple_bend.hpp"

#include <algorithm>
#include <cstring>

namespace p3::app {

RippleBend::~RippleBend() {
	if (layer_) {
		SDL_DestroyTexture(layer_);
	}
	if (white_) {
		SDL_DestroyTexture(white_);
	}
}

bool RippleBend::begin(int width, int height) {
	if (layer_ && (width != width_ || height != height_)) {
		SDL_DestroyTexture(layer_);
		layer_ = nullptr;
	}
	if (!layer_) {
		layer_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, width, height);
		if (!layer_) {
			return false;
		}
		width_ = width;
		height_ = height;
		SDL_SetTextureScaleMode(layer_, SDL_ScaleModeNearest);
		SDL_SetTextureBlendMode(layer_, SDL_BLENDMODE_NONE);
	}
	screen_ = SDL_GetRenderTarget(renderer_);
	if (SDL_SetRenderTarget(renderer_, layer_) != 0) {
		return false;
	}
	Uint8 r = 0;
	Uint8 g = 0;
	Uint8 b = 0;
	Uint8 a = 0;
	SDL_GetRenderDrawColor(renderer_, &r, &g, &b, &a);
	SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
	SDL_RenderClear(renderer_);
	SDL_SetRenderDrawColor(renderer_, r, g, b, a);
	return true;
}

void RippleBend::end(const p3::data::RippleMap& map, uint32_t water, int left, int top, int right, int bottom) {
	SDL_SetRenderTarget(renderer_, screen_);
	SDL_RenderCopy(renderer_, layer_, nullptr, nullptr);
	const int average[3] = {int(water & 0xFF), int((water >> 8) & 0xFF), int((water >> 16) & 0xFF)};
	copy_.clear();
	dark_.clear();
	add_.clear();
	// Each run a quad of four vertices written at once (the indices the same for every quad: quad_index_).
	auto quad = [](std::vector<SDL_Vertex>& v, int x, int y, int len, SDL_Color colour, float u0, float v0, float u1,
					float v1) {
		const size_t base = v.size();
		v.resize(base + 4);
		SDL_Vertex* p = &v[base];
		const float x0 = float(x);
		const float x1 = float(x + len);
		const float y0 = float(y);
		const float y1 = float(y + 1);
		p[0] = {{x0, y0}, colour, {u0, v0}};
		p[1] = {{x1, y0}, colour, {u1, v0}};
		p[2] = {{x1, y1}, colour, {u1, v1}};
		p[3] = {{x0, y1}, colour, {u0, v1}};
	};
	p3::data::RippleMap::Bent run{};
	int len = 0;
	const float w = float(width_);
	const float h = float(height_);
	auto flush = [&]() {
		if (len == 0) {
			return;
		}
		if (run.sx != run.x || run.sy != run.y) {
			quad(copy_, run.x, run.y, len, {255, 255, 255, 255}, float(run.sx) / w, float(run.sy) / h,
				float(run.sx + len) / w, float(run.sy + 1) / h);
		}
		if (run.shade > 0) {
			SDL_Color colour{255, 255, 255, 255};
			uint8_t* c[3] = {&colour.r, &colour.g, &colour.b};
			for (int k = 0; k < 3; ++k) {
				*c[k] = average[k] > 0 ? uint8_t(std::clamp((average[k] - run.shade) * 255 / average[k], 0, 255)) : 0;
			}
			quad(dark_, run.x, run.y, len, colour, 0.5f, 0.5f, 0.5f, 0.5f);
		} else if (run.shade < 0) {
			const uint8_t a = uint8_t(std::min(-run.shade, 255));
			quad(add_, run.x, run.y, len, {a, a, a, 255}, 0.5f, 0.5f, 0.5f, 0.5f);
		}
	};
	map.for_each_bent(0, 0, left, top, right, bottom, [&](const p3::data::RippleMap::Bent& b) {
		if (len > 0 && b.y == run.y && b.x == run.x + len && b.sx == run.sx + len && b.sy == run.sy &&
			b.shade == run.shade) {
			++len;
			return;
		}
		flush();
		run = b;
		len = 1;
	});
	flush();
	const size_t quads = std::max(copy_.size(), std::max(dark_.size(), add_.size())) / 4;
	for (size_t q = quad_index_.size() / 6; q < quads; ++q) {
		for (int k : {0, 1, 2, 0, 2, 3}) {
			quad_index_.push_back(int(4 * q) + k);
		}
	}
	if (!copy_.empty()) {
		SDL_RenderGeometry(renderer_, layer_, copy_.data(), int(copy_.size()), quad_index_.data(),
			int(copy_.size() / 4 * 6));
	}
	if (white()) {
		shade(dark_, SDL_BLENDMODE_MOD);
		shade(add_, SDL_BLENDMODE_ADD);
	}
}

void RippleBend::shade(const std::vector<SDL_Vertex>& v, SDL_BlendMode mode) {
	if (v.empty()) {
		return;
	}
	SDL_SetTextureBlendMode(white_, mode);
	if (software()) {
		for (size_t k = 0; k < v.size(); k += 4) {
			const SDL_Rect at = {int(v[k].position.x), int(v[k].position.y), int(v[k + 1].position.x - v[k].position.x), 1};
			SDL_SetTextureColorMod(white_, v[k].color.r, v[k].color.g, v[k].color.b);
			SDL_RenderCopy(renderer_, white_, nullptr, &at);
		}
		SDL_SetTextureColorMod(white_, 255, 255, 255);
	} else {
		SDL_RenderGeometry(renderer_, white_, v.data(), int(v.size()), quad_index_.data(), int(v.size() / 4 * 6));
	}
}

// A white pixel (the shades: multiplied or added).
SDL_Texture* RippleBend::white() {
	if (!white_) {
		white_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 1, 1);
		if (white_) {
			const uint32_t pixel = 0xFFFFFFFFu;
			SDL_UpdateTexture(white_, nullptr, &pixel, 4);
		}
	}
	return white_;
}

bool RippleBend::software() {
	if (software_ < 0) {
		SDL_RendererInfo info{};
		software_ = SDL_GetRendererInfo(renderer_, &info) == 0 && info.name && std::strcmp(info.name, "software") == 0;
	}
	return software_ > 0;
}

}  // namespace p3::app
