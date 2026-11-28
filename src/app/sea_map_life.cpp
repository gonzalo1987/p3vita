#include "sea_map_life.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "p3data/cpr.hpp"
#include "p3data/game_memory.hpp"
#include "p3data/image.hpp"
#include "p3data/savegame.hpp"
#include "p3data/sound.hpp"
#include "sea_sounds.hpp"
#include "ui_images.hpp"

namespace p3::app {

namespace {

constexpr uint32_t kWeatherSlots = p3::data::global::kShips + 0x20;  // 0x6DD7C0: 16 slots of 12 bytes
constexpr int kStormRise = 30;  // A storm drawn 30 pixels over its place, its shadow at the place (0x4594CC, 0x44B8C6).
constexpr uint8_t kShadowAlpha = 0x78;  // 0x44B8AF: the shadow drawn with the colour 0x78FFFFFF.

std::string archive_text(const p3::data::CprArchive& archive, const char* path) {
	std::vector<uint8_t> data;
	if (!read_cpr_file(archive, path, data)) {
		return std::string();
	}
	return std::string(data.begin(), data.end());
}

}  // namespace

SeaMapLife::SeaMapLife(SDL_Renderer* renderer, const p3::data::CprArchive& archive)
	: renderer_(renderer), archive_(archive) {
	textures_ini_ = archive_text(archive, "scripts/textures.ini");
	const std::string scrollmaps = archive_text(archive, "scripts/scrollmaps.ini");
	load_picture(p3::data::ini_int(scrollmaps, "Wetter", "SturmID", 30003), storm_);
	load_picture(p3::data::ini_int(scrollmaps, "Wetter", "EisbergID", 30002), iceberg_);
	load_picture(p3::data::ini_int(scrollmaps, "Wetter", "FlauteID", 30000), calm_);
	load_picture(p3::data::ini_int(scrollmaps, "Wetter", "SturmschattenID", 30001), shadow_);
}

SeaMapLife::~SeaMapLife() {
	for (Picture* p : {&storm_, &calm_, &iceberg_, &shadow_}) {
		SDL_DestroyTexture(p->texture);
	}
}

bool SeaMapLife::load_picture(int tex, Picture& picture) {
	const std::string section = "TEX" + std::to_string(tex);
	std::string file = p3::data::ini_text(textures_ini_, section, "TextureFile");
	std::replace(file.begin(), file.end(), '\\', '/');
	p3::data::Image image;
	if (file.empty() || !read_cpr_image(archive_, file.c_str(), image)) {
		return false;
	}
	if (p3::data::ini_text(textures_ini_, section, "UseColorKey") == "true") {
		// The colour key transparent, the rest opaque (UseAlpha=false).
		const uint32_t key = uint32_t(std::strtoul(p3::data::ini_text(textures_ini_, section, "ColorKey").c_str(), nullptr, 16));
		for (size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
			uint8_t* p = &image.rgba[i];
			const bool clear = p[0] == uint8_t(key >> 16) && p[1] == uint8_t(key >> 8) && p[2] == uint8_t(key);
			p[3] = clear ? 0 : 0xFF;
		}
	}
	const int count = p3::data::ini_int(textures_ini_, section, "Count", 0);
	picture.frames.assign(size_t(std::max(count, 0)), SDL_Rect{0, 0, 0, 0});
	for (int k = 0; k < count; ++k) {
		const std::string v = p3::data::ini_text(textures_ini_, section, "OffsetNSize" + std::to_string(k));
		SDL_Rect& r = picture.frames[size_t(k)];
		std::sscanf(v.c_str(), "%d %d %d %d", &r.x, &r.y, &r.w, &r.h);
	}
	picture.texture = make_texture(renderer_, image);
	return picture.texture != nullptr;
}

int SeaMapLife::rand15() {
	seed_ = seed_ * 214013u + 2531011u;
	return int((seed_ >> 16) & 0x7FFF);
}

// @fn 0x459380 (the sea map's frame, at 0x44EBC5): the weather's slots of 0x6DD7C0. Each in use (its ship below the
// ships' count, its [+0xA], the sea map's countdown set by a ship of the player seeing it, not 0) gives its kind
// ([+0x2A88 + n]; all 0xFF first), for the kinds 0..2 their frames (48, 30, 15) and a step of 100 ms, and its place (a
// storm's 30 higher); its box (64², a storm's 60 taller) meeting the window with its step's time past asks for its
// sound (0x459527, the kind 3: the box's left top in the map, the window's top twice; the viewer's is 0). (The rest:
// the ice floes by the towns' table, never shown: a later batch. The rectangles it marks to redraw, the viewer
// draws all.) Then the stepping of 0x44B630 and 0x44B970 (the paint runs both, each stepping every slot in use: the
// second does nothing more), from rand(): when [+0x29E8 + 4n] is past, a new time `now − ftol(step · frames · r /
// −4)` and the way forward when r ≤ 0.5 (r = rand() / 32767); forward at the frame 0, back at the last (clamped);
// each step a frame on or back.
void SeaMapLife::frame(const p3::data::SaveGame& save, SeaSounds* sounds, int camera_x, int camera_y, int width,
	int height, uint32_t now) {
	const p3::data::GlobalMemory& g = save.globals;
	const uint16_t ships = g.u16(p3::data::global::kShipCount);
	const SDL_Rect window = {0, 0, width, height};
	constexpr int top = 0;  // The window's top [+0x18]: the viewer's map starts at the screen's.
	for (Slot& s : slots_) {
		s.kind = 0xFF;
	}
	for (int n = 0; n < 16; ++n) {
		const uint32_t e = kWeatherSlots + 12 * uint32_t(n);
		if (g.u16(e) >= ships || g.u16(e + 0xA) == 0) {
			continue;
		}
		Slot& s = slots_[size_t(n)];
		const int16_t x = int16_t(g.u16(e + 4));
		const int16_t y = int16_t(g.u16(e + 6));
		const uint16_t kind = g.u16(e + 8);
		SDL_Rect box = {x - camera_x - 32, y - camera_y + top - 32, 64, 64};
		if (kind == 0) {
			box.y -= 30;
			box.h += 60;
		}
		SDL_Rect seen;
		const bool shown = SDL_IntersectRect(&box, &window, &seen) == SDL_TRUE;
		s.kind = uint8_t(kind);
		if (kind <= 2) {
			static constexpr uint8_t kFrames[3] = {0x30, 0x1E, 0x0F};
			s.frames = kFrames[kind];
			s.step = 100;
		}
		s.x = x;
		s.y = kind == 0 ? int16_t(y - kStormRise) : y;
		if (shown && s.step_at < now && sounds) {
			sounds->play(3, uint16_t(n), seen.x + camera_x, seen.y + camera_y + top, int(kind), now);
		}
	}
	// 0x44B630 / 0x44B970: the stepping.
	for (Slot& s : slots_) {
		if (s.kind >= 0x10) {
			continue;
		}
		if (s.turn_at < now) {
			const float r = float(rand15()) / 32767.0f;
			const int wait = int(double(s.step) * double(s.frames) * double(r) / -4.0);
			s.turn_at = now - uint32_t(wait);
			s.forward = r <= 0.5f ? 1 : 0;
		}
		if (s.frame == 0) {
			s.forward = 1;
		}
		if (int(s.frame) >= int(s.frames) - 1) {
			s.forward = 0;
			s.frame = uint8_t(s.frames - 1);
		}
		if (s.step_at < now) {
			if (s.forward) {
				if (s.frame < s.frames) {
					++s.frame;
				}
			} else if (s.frame > 0) {
				--s.frame;
			}
			s.step_at = now + s.step;
		}
	}
}

// 0x44B630's and 0x44B970's drawing: the frame of the slot's picture (the iceberg's, the storm's, the calm's) with
// its left top half its size left and up of its place, shown when it meets the window; a storm first draws its
// shadow's frame 0 at that left top 30 pixels lower, alpha 0x78.
void SeaMapLife::draw_slot(int n, int camera_x, int camera_y, int width, int height) const {
	const Slot& s = slots_[size_t(n)];
	const Picture& p = s.kind == 0 ? storm_ : s.kind == 1 ? calm_ : iceberg_;
	if (!p.texture || s.frame >= p.frames.size()) {
		return;
	}
	const SDL_Rect& src = p.frames[s.frame];
	const int x = s.x - camera_x - src.w / 2;
	const int y = s.y - camera_y - src.h / 2;  // (+ the window's top, 0 here)
	if (!(x < width && y < height && y + src.h > 0 && x + src.w > 0)) {
		return;
	}
	if (s.kind == 0 && shadow_.texture && !shadow_.frames.empty()) {
		const SDL_Rect& f = shadow_.frames[0];
		const SDL_Rect dst = {x, y + kStormRise, f.w, f.h};
		SDL_SetTextureAlphaMod(shadow_.texture, kShadowAlpha);
		SDL_RenderCopy(renderer_, shadow_.texture, &f, &dst);
		SDL_SetTextureAlphaMod(shadow_.texture, 255);
	}
	const SDL_Rect dst = {x, y, src.w, src.h};
	SDL_RenderCopy(renderer_, p.texture, &src, &dst);
}

// @fn 0x44B630 (the paint, before the ships): the stepping (in frame()) and the icebergs (kind 2).
void SeaMapLife::draw_icebergs(int camera_x, int camera_y, int width, int height) const {
	for (int n = 0; n < 16; ++n) {
		if (slots_[size_t(n)].kind == 2) {
			draw_slot(n, camera_x, camera_y, width, height);
		}
	}
}

// @fn 0x44B970 (the paint's last): the stepping (in frame()) and the storms (kind 0) and calms (kind 1).
void SeaMapLife::draw_storms(int camera_x, int camera_y, int width, int height) const {
	for (int n = 0; n < 16; ++n) {
		const uint8_t kind = slots_[size_t(n)].kind;
		if (kind == 0 || kind == 1) {
			draw_slot(n, camera_x, camera_y, width, height);
		}
	}
}

}  // namespace p3::app
