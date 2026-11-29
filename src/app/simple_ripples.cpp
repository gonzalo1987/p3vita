#include "simple_ripples.hpp"

#include <algorithm>

namespace p3::app {

SimpleRipples::~SimpleRipples() {
	if (texture_) {
		SDL_DestroyTexture(texture_);
	}
}

void SimpleRipples::reset() {
	if (texture_) {
		SDL_DestroyTexture(texture_);
		texture_ = nullptr;
	}
	w_ = 0;
	h_ = 0;
	now_.clear();
	last_.clear();
	water_.clear();
	pixels_.clear();
	masked_ = false;
}

void SimpleRipples::drop(int x, int y, int strength) {
	const int cx = x / kCell - x_;
	const int cy = y / kCell - y_;
	if (cx < 1 || cy < 1 || cx >= w_ - 1 || cy >= h_ - 1) {
		return;
	}
	const size_t i = size_t(cy) * size_t(w_) + size_t(cx);
	if (!water_.empty() && !water_[i]) {
		return;
	}
	now_[i] = int16_t(std::clamp(int(now_[i]) + strength, -12000, 12000));
}

void SimpleRipples::step(int camera_x, int camera_y, int view_width, int view_height, uint32_t now,
	const std::function<bool(int x, int y)>& water) {
	const int w = view_width / kCell + 2 * kMargin + 1;
	const int h = view_height / kCell + 2 * kMargin + 1;
	const int fx = camera_x / kCell - kMargin;
	const int fy = camera_y / kCell - kMargin;
	if (w != w_ || h != h_) {
		w_ = w;
		h_ = h;
		x_ = fx;
		y_ = fy;
		now_.assign(size_t(w) * size_t(h), 0);
		last_.assign(size_t(w) * size_t(h), 0);
		pixels_.assign(size_t(w) * size_t(h), 0);
		masked_ = false;
		if (texture_) {
			SDL_DestroyTexture(texture_);
		}
		texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
		if (texture_) {
			SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_BLEND);
			SDL_SetTextureScaleMode(texture_, SDL_ScaleModeLinear);
		}
		time_ = now;
	}
	if (fx != x_ || fy != y_) {
		// The camera moved: the field goes with the area (what leaves it is lost).
		const int dx = fx - x_, dy = fy - y_;
		for (std::vector<int16_t>* f : {&now_, &last_}) {
			std::vector<int16_t> moved(f->size(), 0);
			for (int y = 0; y < h; ++y) {
				const int sy = y + dy;
				if (sy < 0 || sy >= h) {
					continue;
				}
				for (int x = 0; x < w; ++x) {
					const int sx = x + dx;
					if (sx >= 0 && sx < w) {
						moved[size_t(y) * size_t(w) + size_t(x)] = (*f)[size_t(sy) * size_t(w) + size_t(sx)];
					}
				}
			}
			f->swap(moved);
		}
		x_ = fx;
		y_ = fy;
		masked_ = false;
	}
	if (!masked_) {
		water_.clear();
		if (water) {
			water_.assign(size_t(w) * size_t(h), 0);
			for (int y = 0; y < h; ++y) {
				for (int x = 0; x < w; ++x) {
					water_[size_t(y) * size_t(w) + size_t(x)] =
						water((x_ + x) * kCell + kCell / 2, (y_ + y) * kCell + kCell / 2) ? 1 : 0;
				}
			}
		}
		masked_ = true;
	}
	// The classic spread: each cell the half of its four neighbours' sum less its value of the step before, a
	// sixteenth lost each step; nothing on the land.
	int steps = 0;
	while (now - time_ >= kStepMs && steps < 4) {
		time_ += kStepMs;
		++steps;
		for (int y = 1; y < h - 1; ++y) {
			for (int x = 1; x < w - 1; ++x) {
				const size_t i = size_t(y) * size_t(w) + size_t(x);
				if (!water_.empty() && !water_[i]) {
					last_[i] = 0;
					continue;
				}
				int v = ((int(now_[i - 1]) + now_[i + 1] + now_[i - size_t(w)] + now_[i + size_t(w)]) >> 1) - last_[i];
				v -= v >> 4;
				last_[i] = int16_t(std::clamp(v, -12000, 12000));
			}
		}
		now_.swap(last_);
	}
	if (now - time_ > 4 * kStepMs) {
		time_ = now;  // Far behind (a slow frame): it doesn't catch up.
	}
}

void SimpleRipples::draw(int camera_x, int camera_y, int top) {
	if (!texture_ || w_ < 3 || h_ < 3) {
		return;
	}
	const int w = w_, h = h_;
	bool any = false;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			const size_t i = size_t(y) * size_t(w) + size_t(x);
			uint32_t px = 0;
			if (x > 0 && y > 0 && x < w - 1 && y < h - 1) {
				const int d =
					(int(now_[i - 1]) - now_[i + 1]) + (int(now_[i - size_t(w)]) - now_[i + size_t(w)]);
				if (d > 12) {
					px = uint32_t(std::min(170, d / 3)) << 24 | 0xFFFFFF;  // RGBA32 words: alpha high, white.
					any = true;
				} else if (d < -12) {
					px = uint32_t(std::min(90, -d / 5)) << 24 | 0x302010;
					any = true;
				}
			}
			pixels_[i] = px;
		}
	}
	if (!any) {
		return;
	}
	SDL_UpdateTexture(texture_, nullptr, pixels_.data(), w * 4);
	const SDL_Rect dst = {x_ * kCell - camera_x + kCell / 2, top + y_ * kCell - camera_y + kCell / 2, w * kCell,
		h * kCell};
	SDL_RenderCopy(renderer_, texture_, nullptr, &dst);
}

}  // namespace p3::app
