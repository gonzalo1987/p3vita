#include "sea_map_life.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <utility>

#include "p3data/cpr.hpp"
#include "p3data/game_fixes.hpp"
#include "p3data/game_memory.hpp"
#include "p3data/image.hpp"
#include "p3data/navigation.hpp"
#include "p3data/sailing.hpp"
#include "p3data/savegame.hpp"
#include "p3data/seamap.hpp"
#include "p3data/sound.hpp"
#include "sea_sounds.hpp"
#include "ui_images.hpp"

namespace p3::app {

namespace {

constexpr uint32_t kWeatherSlots = p3::data::global::kShips + 0x20;  // 0x6DD7C0: 16 slots of 12 bytes
constexpr int kStormRise = 30;  // A storm drawn 30 pixels over its place, its shadow at the place (0x4594CC, 0x44B8C6).
constexpr uint8_t kShadowAlpha = 0x78;  // 0x44B8AF: the shadow drawn with the colour 0x78FFFFFF.
// The sea map window's top ([+0x18]): the top bar's left piece's height (0x425D8F, HauptscreenA*.bmp: 42 pixels).
constexpr int kWindowTop = 42;
// The map's frame: the navigation's points are the map's less 68 (the glints' water, 0x4585A4; storms.cpp's border).
constexpr int kMapBorder = 0x44;

// An area of the animals' tables: its chance in % and its rectangle (x, y, right, bottom).
struct Area {
	double chance;
	int16_t x, y, right, bottom;
};

// 0x66D918 (the chances, %), 0x66D8C8 (the rectangles): the whales.
constexpr Area kWhaleAreas[10] = {
	{20.35, 68, 68, 580, 189},
	{62.45, 311, 190, 579, 903},
	{0.78, 237, 375, 310, 439},
	{1.2, 247, 591, 310, 705},
	{1.85, 216, 706, 310, 825},
	{5.96, 580, 540, 957, 636},
	{1.5, 580, 637, 723, 700},
	{2.5, 1440, 68, 1507, 180},
	{2.45, 1560, 327, 1610, 474},
	{0.96, 1611, 351, 1716, 378},
};
// 0x66D858 (the chances, %), 0x66D7E8 (the rectangles): the waves.
constexpr Area kWaveAreas[14] = {
	{21.96, 306, 68, 597, 543},
	{14.83, 277, 544, 789, 726},
	{13.11, 204, 727, 672, 903},
	{20.05, 336, 904, 663, 1290},
	{2.19, 334, 1291, 420, 1449},
	{3.69, 792, 545, 978, 669},
	{2.51, 930, 670, 1029, 828},
	{1.2, 972, 829, 1068, 906},
	{2.53, 1110, 1101, 1328, 1173},
	{4.47, 1329, 1040, 1614, 1138},
	{4.84, 1299, 937, 1590, 1041},
	{3.17, 1440, 804, 1590, 936},
	{2.93, 1560, 442, 1611, 798},
	{2.52, 1560, 351, 1734, 441},
};
// 0x66D9D8 (the chances, %), 0x66D968 (the rectangles): the fish.
constexpr Area kFishAreas[14] = {
	{22.51, 306, 68, 597, 543},
	{15.2, 277, 544, 789, 726},
	{13.44, 204, 727, 672, 903},
	{19.97, 336, 904, 663, 1279},
	{2.09, 334, 1280, 417, 1433},
	{3.79, 792, 545, 978, 669},
	{2.58, 930, 670, 1029, 828},
	{0.97, 972, 829, 1068, 890},
	{2.59, 1110, 1101, 1328, 1173},
	{3.65, 1329, 1040, 1535, 1148},
	{4.97, 1299, 937, 1590, 1041},
	{3.25, 1440, 804, 1590, 936},
	{3.09, 1560, 418, 1609, 798},
	{1.9, 1560, 351, 1734, 417},
};

// The gull's 8 ways (0x459354's table): its step in x and y, 0.2 pixels (0x66DB78) a frame.
constexpr int8_t kGullWays[8][2] = {{1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}};
constexpr float kGullStep = 0.2f;
// The roebucks' places (0x45912F, 0x4591EB: the screen's y without the window's top).
constexpr int kRoebucks[2][2] = {{0x66C, 0x661}, {0x7C4, 0x262}};
// The ice floes: 0x66D76C, the 3 areas a town's symbol is looked for in (x, y, right, bottom: inside, the edges out);
// 0x69852C, the floe's place in each (its middle).
constexpr int16_t kFloeAreas[3][4] = {{442, 1521, 658, 1691}, {2265, 147, 2332, 453}, {1497, 1263, 1578, 1444}};
constexpr int16_t kFloePlaces[3][2] = {{503, 1468}, {2258, 343}, {1533, 1253}};
constexpr uint32_t kFrozen = 0x4000000;  // A town's [+0x2C8]: its harbour frozen (the event 0x35 thaws it).

std::string archive_text(const p3::data::CprArchive& archive, const char* path) {
	std::vector<uint8_t> data;
	if (!read_cpr_file(archive, path, data)) {
		return std::string();
	}
	return std::string(data.begin(), data.end());
}

bool meets(const SDL_Rect& a, const SDL_Rect& b) {
	return SDL_HasIntersection(&a, &b) == SDL_TRUE;
}

// Water at the navigation's point (x, y), the grid's cells 3.536 pixels: 0x4474D0 as the engine's fn_4474d0 takes it
// (here with the viewer's NavData).
bool water_at(const p3::data::NavData* nav, int16_t x, int16_t y) {
	constexpr int32_t scale = 0xDD0;  // [0x66E0D0]
	const int32_t cx = (int32_t(x) * 1000 + scale / 2) / scale;
	const int32_t cy = (int32_t(y) * 1000 + scale / 2) / scale;
	if (!nav || cy >= nav->height() || cx >= nav->width() || y < 0 || x < 0 || cy < 0 || cx < 0) {
		return false;
	}
	return nav->is_water(cx, cy);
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
	// 0x44AACB..0x44AB0C: the chosen ships' arrow's bob.
	bob_height_ = p3::data::ini_int(scrollmaps, "Navmap0", "WippHoehe", 10);
	bob_wait_ = p3::data::ini_int(scrollmaps, "Navmap0", "WippGeschwindigkeit", 50);
	drag_point_tex_ = p3::data::ini_int(scrollmaps, "Navmap0", "DragPointID", 30022);  // [+0xC0] (0x44A3B3)
	// 0x44A6C4..0x44A9CB: [ANIM0] the whales, [ANIM2] the glints, [ANIM3..6] the fish, [ANIM7] the waves, [ANIM8..15]
	// the gull, [ANIM16], [ANIM17] the roebucks, [ANIM18] the route's cross, [ANIM19] the ice floes.
	load_anim(scrollmaps, 0, whale_def_);
	load_anim(scrollmaps, 18, cross_def_);
	cross_.def = &cross_def_;
	load_anim(scrollmaps, 2, glint_def_);
	for (int k = 0; k < 4; ++k) {
		load_anim(scrollmaps, 3 + k, fish_defs_[size_t(k)]);
	}
	load_anim(scrollmaps, 7, wave_def_);
	for (int k = 0; k < 8; ++k) {
		load_anim(scrollmaps, 8 + k, gull_defs_[size_t(k)]);
	}
	load_anim(scrollmaps, 16, roebuck_defs_[0]);
	load_anim(scrollmaps, 17, roebuck_defs_[1]);
	load_anim(scrollmaps, 19, floe_def_);
	for (Anim& a : whales_) {
		a.def = &whale_def_;
	}
	for (Anim& a : glints_) {
		a.def = &glint_def_;
	}
	for (Anim& a : waves_) {
		a.def = &wave_def_;
	}
	for (size_t k = 0; k < fish_.size(); ++k) {
		fish_[k].def = &fish_defs_[k];
	}
	for (size_t k = 0; k < gulls_.size(); ++k) {
		gulls_[k].def = &gull_defs_[k];
	}
	for (size_t k = 0; k < roebucks_.size(); ++k) {
		roebucks_[k].def = &roebuck_defs_[k];
	}
	for (Anim& a : floes_) {
		a.def = &floe_def_;
	}
}

SeaMapLife::~SeaMapLife() {
	for (Picture* p : {&storm_, &calm_, &iceberg_, &shadow_}) {
		SDL_DestroyTexture(p->texture);
	}
	for (auto& [tex, p] : pictures_) {
		SDL_DestroyTexture(p.texture);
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

const SeaMapLife::Picture* SeaMapLife::picture(int tex) {
	auto it = pictures_.find(tex);
	if (it == pictures_.end()) {
		it = pictures_.emplace(tex, Picture{}).first;
		load_picture(tex, it->second);
	}
	return it->second.texture ? &it->second : nullptr;
}

// @fn 0x4ACF90 (vtable +8 of the animation, called with the file and n) and @fn 0x4C6390 (its timer): [ANIMn]'s Count frames
// «FrameK=tex frame x y . w h .», TimerIDs's [TIMERn] with Count times after an entry 0.
void SeaMapLife::load_anim(const std::string& scrollmaps, int n, AnimDef& def) {
	const std::string section = "ANIM" + std::to_string(n);
	const int count = p3::data::ini_int(scrollmaps, section, "Count", 0);
	for (int k = 0; k < count; ++k) {
		const std::string v = p3::data::ini_text(scrollmaps, section, "Frame" + std::to_string(k));
		int tex = 0, frame = 0, dx = 0, dy = 0, z = 0, w = 0, h = 0;
		if (std::sscanf(v.c_str(), "%d %d %d %d %d %d %d", &tex, &frame, &dx, &dy, &z, &w, &h) < 7) {
			continue;
		}
		def.frames.push_back({picture(tex), frame, dx, dy});
		def.w = std::max(def.w, dx + w);
		def.h = std::max(def.h, dy + h);
	}
	const std::string timer = "TIMER" + std::to_string(p3::data::ini_int(scrollmaps, section, "TimerIDs", 0));
	const int times = p3::data::ini_int(scrollmaps, timer, "Count", 0);
	const std::string list = p3::data::ini_text(scrollmaps, timer, "Times");
	def.times.push_back(0.0f);
	const char* p = list.c_str();
	for (int k = 0; k < times; ++k) {
		char* end = nullptr;
		const long t = std::strtol(p, &end, 10);
		if (end == p) {
			break;
		}
		def.times.push_back(float(t));
		p = end;
	}
}

// @fn 0x4AD8D0 (the animation's start, run with loop) → @fn 0x4C60D0 (its timer from now); @fn 0x4AD900 is `running`.
void SeaMapLife::start(Anim& a, bool loop, uint32_t now) {
	a.running = true;
	a.loop = loop;
	a.start = now;
}

// @fn 0x4AD540 (vtable +0x9C of the animation: its drawing) with its timer's @fn 0x4C6000 and @fn 0x4C5E50: the time
// since its start (past its total and not looping, the timer stops: its last entry; looping, modulo its total) in the
// segment [times[i], times[i + 1]) gives the entry i + 1 and the fraction of the segment; the frame is that entry ·
// frames / entries (1 for all the sea map's), one less in the segment's first half while it runs. Then @fn 0x4AD680
// draws that frame's picture at the place.
void SeaMapLife::draw_anim(Anim& a, int camera_x, int camera_y, uint32_t now) {
	const AnimDef& d = *a.def;
	const size_t n = d.times.size();
	if (d.frames.empty() || n == 0) {
		return;
	}
	int entry = 1;
	float fraction = 0.0f;
	const float total = d.times.back();
	if (now >= a.start && n >= 2) {
		float t = float(now - a.start);
		if (!a.loop && float(a.start) + total <= float(now)) {
			a.running = false;
			entry = int(n) - 1;
		} else {
			if (total != 0.0f) {
				const float phase = t / total;
				t = (phase - std::floor(phase)) * total;
			}
			size_t i = 0;
			while (i + 2 < n && !(d.times[i] <= t && t < d.times[i + 1])) {
				++i;
			}
			entry = int(i) + 1;
			const float span = d.times[i + 1] - d.times[i];
			fraction = span != 0.0f ? (t - d.times[i]) / span * 100.0f : 0.0f;
		}
	}
	int frame = int(float(entry) * float(d.frames.size()) / float(n));
	if (a.running && fraction < 50.0f) {
		--frame;
	}
	frame = std::clamp(frame, 0, int(d.frames.size()) - 1);
	const AnimFrame& f = d.frames[size_t(frame)];
	if (!f.picture || f.frame < 0 || size_t(f.frame) >= f.picture->frames.size()) {
		return;
	}
	const SDL_Rect& src = f.picture->frames[size_t(f.frame)];
	const SDL_Rect dst = {a.x + f.dx - camera_x, a.y + f.dy - camera_y, src.w, src.h};
	SDL_RenderCopy(renderer_, f.picture->texture, &src, &dst);
}

int SeaMapLife::rand15() {
	seed_ = seed_ * 214013u + 2531011u;
	return int((seed_ >> 16) & 0x7FFF);
}

SDL_Texture* SeaMapLife::tex_frame(int tex, int frame, SDL_Rect& rect) {
	const Picture* p = picture(tex);
	if (!p || frame < 0 || size_t(frame) >= p->frames.size()) {
		return nullptr;
	}
	rect = p->frames[size_t(frame)];
	return p->texture;
}

void SeaMapLife::lose(const p3::data::SaveGame& save, uint16_t ship) {
	if (save.settings.u8(0xD) == 0) {
		return;
	}
	for (const Fading& f : fading_) {
		if (f.ship == ship) {
			return;
		}
	}
	fading_.push_back({ship, 0xFF, save.globals.u32(p3::data::global::kWorldTick)});
}

namespace {
// 0x66EA90, 0x66EA98: the map's pixels in one of the minimap's.
constexpr double kMinimapScaleX = 2400.0 / 260.0;
constexpr double kMinimapScaleY = 1800.0 / 227.0;
}  // namespace

void SeaMapLife::minimap_frame(const p3::data::SaveGame& save, uint32_t now) {
	const p3::data::GlobalMemory& g = save.globals;
	const uint32_t towns = std::min<uint32_t>(g.u32(p3::data::global::kWorldTownCount), uint32_t(save.towns.size()));
	if (minimap_towns_.size() != towns) {
		// 0x46D076: each town's point, its symbol's place (the town table's [+0], [+4]) scaled and rounded.
		minimap_towns_.assign(towns, MinimapFlash{});
		for (uint32_t t = 0; t < towns; ++t) {
			const uint32_t row = 0x6DDB90 + 0x34 * g.u8(0x6DE4B8 + t);
			minimap_towns_[t].x = int16_t(int(double(g.s32(row)) / kMinimapScaleX + 0.5));
			minimap_towns_[t].y = int16_t(int(double(g.s32(row + 4)) / kMinimapScaleY + 0.5));
		}
		minimap_docked_.assign(towns, 0);
		minimap_started_ = false;
	}
	// 0x46E554: the pulse.
	if (minimap_pulse_at_ < now) {
		minimap_pulse_at_ += 0x23;
		if (minimap_pulse_at_ < now) {
			minimap_pulse_at_ = now;
		}
		const int next = int(minimap_pulse_) + int(minimap_pulse_step_);
		if (next > 0xFF) {
			minimap_pulse_ = 0xFF;
			minimap_pulse_step_ = int8_t(-minimap_pulse_step_);
		} else if (next < 0) {
			minimap_pulse_ = 0;
			minimap_pulse_step_ = int8_t(-minimap_pulse_step_);
		} else {
			minimap_pulse_ = uint8_t(next);
		}
	}
	// 0x46E5CC: the towns' flashes out below 0; 0x46E642: the alarms' (0x46F4C0 takes one out).
	for (MinimapFlash& f : minimap_towns_) {
		if (f.on && f.alpha < 0) {
			f.on = false;
		}
	}
	minimap_alarms_.erase(std::remove_if(minimap_alarms_.begin(), minimap_alarms_.end(),
							  [](const MinimapFlash& f) { return f.alpha < 0; }),
		minimap_alarms_.end());
	// 0x46E6DD..0x46E863: the towns with a ship of the player's docked; one new there flashes.
	std::vector<uint8_t> docked(towns, 0);
	if (save.player >= 0 && size_t(save.player) < save.merchants.size()) {
		const uint32_t ships = std::min<uint32_t>(g.u16(p3::data::global::kShipCount), uint32_t(save.ships.size()));
		for (uint32_t s = save.merchants[size_t(save.player)].memory.u16(0xE); s < ships;
			 s = save.ships[s].memory.u16(0x4)) {
			const p3::data::ShipMemory& ship = save.ships[s].memory;
			if (ship.u8(0x39) < towns && ship.u16(0x134) < 4) {
				docked[ship.u8(0x39)] = 1;
			}
		}
	}
	for (uint32_t t = 0; t < towns && minimap_started_; ++t) {
		if (docked[t] != minimap_docked_[t] && docked[t]) {
			minimap_towns_[t].alpha = 0xFF;
			minimap_towns_[t].on = true;
		}
	}
	minimap_docked_ = docked;
	minimap_started_ = true;
}

void SeaMapLife::minimap_alarm(int x, int y) {
	const int16_t mx = int16_t(int(double(uint16_t(x)) / kMinimapScaleX + 0.5));
	const int16_t my = int16_t(int(double(uint16_t(y)) / kMinimapScaleY + 0.5));
	for (const MinimapFlash& f : minimap_alarms_) {
		if (f.x == mx && f.y == my) {
			return;
		}
	}
	MinimapFlash f;
	f.x = mx;
	f.y = my;
	f.alpha = 0xFF;
	f.on = true;
	minimap_alarms_.push_back(f);
}

SDL_Texture* SeaMapLife::arrow(SDL_Rect& frame) {
	const Picture* p = picture(30039);  // 0x7557 (0x44CC22, 0x44F09B)
	if (!p || p->frames.empty()) {
		return nullptr;
	}
	frame = p->frames[0];
	return p->texture;
}

// The sea map's frame (0x44DCE0), its parts for the arrows. 0x44F000..0x44F0A7: with chosen ships ([+0x2B29]), the
// bob [+0x2B0C] one up or down each WippGeschwindigkeit ms, turning down past WippHoehe (at it or over: from 10 the
// first rise ends at 11) and up at 0; without, 10. 0x44F243..0x44F42B: a target's flash, each 35 ms (its time on by
// 35, or now if behind), its alpha up by its step; past 255 it is 255 and the step turns; under 0 it is 0, the step
// turns and the flash ends.
void SeaMapLife::ships_frame(size_t chosen, uint32_t now) {
	if (chosen == 0) {
		bob_ = 10;
	} else if (bob_at_ < now) {
		if (bob_down_) {
			bob_ = uint16_t(bob_ - 1);
			if (bob_ == 0) {
				bob_down_ = false;
			}
		} else {
			++bob_;
			if (bob_ >= bob_height_) {
				bob_down_ = true;
			}
		}
		bob_at_ = now + uint32_t(uint16_t(bob_wait_));
	}
	if (flash_ship_ == 0xFFFF || flash_at_ >= now) {
		return;
	}
	flash_at_ += 0x23;
	if (flash_at_ < now) {
		flash_at_ = now;
	}
	const int next = int(flash_alpha_) + int(flash_step_);
	if (next > 0xFF) {
		flash_alpha_ = 0xFF;
		flash_step_ = int8_t(-flash_step_);
	} else if (next < 0) {
		flash_alpha_ = 0;
		flash_step_ = int8_t(-flash_step_);
		flash_ship_ = 0xFFFF;
	} else {
		flash_alpha_ = uint8_t(next);
	}
}

// @fn 0x44F680 (the sea map shown; the rest of it is the viewer's: the view centred, the sounds stopped): the gull's
// first way (+0x10E0, up-right) started, looping, at (1200, 900), its turn at once.
void SeaMapLife::shown(uint32_t now) {
	start(gulls_[0], true, now);
	gull_x_ = 1200.0f;
	gull_y_ = 900.0f;
	gulls_[0].x = int(gull_x_);
	gulls_[0].y = int(gull_y_) - kWindowTop;
	gull_turn_at_ = now;
}

// @fn 0x4516B0 (the sea map's frame, at 0x44EB88), its list [+0x28A4] ([+0x2908] of them): along the local player's
// ships (his [+0xE], each its [+0x4]), those sailing (0xF) or 0x16: first the two in their sight ([+0x50], [+0x52]) in
// the state 0x16, 0x12 or 0xF, then the ship itself or, in a convoy, its convoy's guide (the convoy's [+0x10]), each
// whose picture (52 × 56, centred on its place) meets the view; then sorted by their y (each put before the first one
// lower down: a ship seen by two comes twice). Its ships are those the paint draws (0x44CBF0) and that ask for their
// sound (kind 4, the picture 5 wider: in the order found, `found`). (The window shown, 0x4B2200: always here.)
std::vector<uint16_t> SeaMapLife::view_ships(const p3::data::SaveGame& save, const SDL_Rect& view,
	std::vector<uint16_t>* found_order) {
	const p3::data::GlobalMemory& g = save.globals;
	const uint32_t count = g.u16(p3::data::global::kShipCount);
	std::vector<std::pair<int, uint16_t>> found;
	auto shown = [&](uint32_t s) {
		const p3::data::SavedShip& ship = save.ships[s];
		const SDL_Rect box = {(ship.x() >> 16) - p3::data::kShipSpriteWidth / 2,
			(ship.y() >> 16) - p3::data::kShipSpriteHeight / 2, p3::data::kShipSpriteWidth, p3::data::kShipSpriteHeight};
		if (meets(box, view)) {
			found.push_back({ship.y() >> 16, uint16_t(s)});
		}
	};
	if (save.player < 0 || size_t(save.player) >= save.merchants.size() ||
		uint32_t(save.player) >= g.u16(p3::data::global::kWorldMerchantCount)) {
		return {};
	}
	const uint32_t convoys = save.convoy_count();
	for (uint32_t s = save.merchants[size_t(save.player)].memory.u16(0xE); s < count && s < save.ships.size();
		 s = save.ships[s].memory.u16(0x4)) {
		const p3::data::ShipMemory& ship = save.ships[s].memory;
		const uint16_t state = ship.u16(0x134);
		if (state != 0xF && state != 0x16) {
			continue;
		}
		for (const uint16_t seen : {ship.u16(0x50), ship.u16(0x52)}) {
			if (seen == 0xFFFF || seen >= save.ships.size()) {
				continue;
			}
			const uint16_t t = save.ships[seen].memory.u16(0x134);
			if (t == 0x16 || t == 0x12 || t == 0xF) {
				shown(seen);
			}
		}
		const uint16_t convoy = ship.u16(0x8);
		if (convoy >= convoys || convoy >= save.convoys.size()) {
			shown(s);
		} else if (const uint16_t guide = save.convoys[convoy].u16(0x10); guide < save.ships.size()) {
			shown(guide);
		}
	}
	std::vector<uint16_t> list;
	std::vector<int> ys;
	for (const auto& [y, s] : found) {
		if (found_order) {
			found_order->push_back(s);
		}
		size_t at = 0;
		while (at < ys.size() && !(ys[at] > y)) {
			++at;
		}
		ys.insert(ys.begin() + std::ptrdiff_t(at), y);
		list.insert(list.begin() + std::ptrdiff_t(at), s);
	}
	return list;
}

void SeaMapLife::frame(const p3::data::SaveGame& save, const p3::data::NavData* nav, SeaSounds* sounds, int camera_x,
	int camera_y, int width, int height, size_t chosen, uint32_t now) {
	const SDL_Rect view = {camera_x, camera_y, width, height};
	now_ = now;
	// 0x4516B0 (at 0x44EB88): the list, each ship found whose picture, 5 pixels wider all round, meets the view asking
	// for its sound (0x451DD4, the kind 4) at that box's left top: on the screen, as the game passes it (a bug: 0x45A5F0
	// takes the map's points, so the ships are only heard by the map's left top); in the map's pixels with the fixes on.
	std::vector<uint16_t> found;
	ships_ = view_ships(save, view, &found);
	if (sounds) {
		const bool fix = p3::data::fix_game_bugs();
		for (const uint16_t i : found) {
			const p3::data::SavedShip& ship = save.ships[i];
			const SDL_Rect box = {(ship.x() >> 16) - p3::data::kShipSpriteWidth / 2 - 5,
				(ship.y() >> 16) - p3::data::kShipSpriteHeight / 2 - 5, p3::data::kShipSpriteWidth + 10,
				p3::data::kShipSpriteHeight + 10};
			if (meets(box, view)) {
				sounds->play(4, i, fix ? box.x : box.x - camera_x, fix ? box.y : box.y - camera_y, 0, now);
			}
		}
	}
	step_animals(save, nav, view, now);
	step_weather(save, sounds, view, now);
	ships_frame(chosen, now);
}

// @fn 0x458050 (the sea map's frame, at 0x44EBBE): the animals and the waves, from rand(). An animation not running
// takes a new place each frame and starts with a chance; a running one only follows the view (the viewer keeps the
// places in the map). The rectangles it marks to redraw, the viewer draws all.
void SeaMapLife::step_animals(const p3::data::SaveGame& save, const p3::data::NavData* nav, const SDL_Rect& view,
	uint32_t now) {
	// A place at random in an area at random of a table (the cumulative chance in a float, 0x4580D6).
	auto place = [&](const Area* areas, int count, Anim& a) {
		const float r = chance() * 100.0f;
		float sum = 0.0f;
		for (int i = 0; i < count; ++i) {
			sum = float(double(sum) + areas[i].chance);
			if (r < sum) {
				const Area& z = areas[i];
				a.x = int(double(z.right - z.x) * double(chance()) + double(z.x));
				a.y = int(double(z.bottom - z.y) * double(chance()) + double(z.y));
				return;
			}
		}
	};
	// The ships of the window's list ([+0x28A4], [+0x2908], made by 0x4516B0 just before).
	std::vector<SDL_Point> ships;
	for (const uint16_t i : ships_) {
		ships.push_back({save.ships[i].x() >> 16, save.ships[i].y() >> 16});
	}

	// The whales: 1 % if shown, no running fish over it and no ship of the list within 200 pixels; once.
	for (Anim& w : whales_) {
		if (w.running) {
			continue;
		}
		place(kWhaleAreas, 10, w);
		if (chance() >= 0.01f || !meets(w.rect(), view)) {
			continue;
		}
		bool free = true;
		for (const Anim& f : fish_) {
			free = free && !(f.running && meets(f.rect(), w.rect()));
		}
		for (size_t i = 0; free && i < ships.size(); ++i) {
			const int dx = ships[i].x - w.x;
			const int dy = ships[i].y - w.y;
			free = dx * dx + dy * dy >= 0x9C40;
		}
		if (free) {
			start(w, false, now);
		}
	}
	// The glints: a place at random in the view, 68 pixels right and down (the water asked 68 up and left of it); 10 %
	// on water; once.
	for (Anim& g : glints_) {
		if (g.running) {
			continue;
		}
		g.x = int(chance() * float(view.w) + float(view.x) + 68.0f);
		g.y = int(chance() * float(view.h) + float(kWindowTop) + float(view.y) + 68.0f) - kWindowTop;
		const bool water = water_at(nav, int16_t(g.x - kMapBorder), int16_t(g.y - kMapBorder));
		if (chance() > 0.9f && water) {
			start(g, false, now);
		}
	}
	// The waves: 10 % if shown; once.
	for (Anim& w : waves_) {
		if (w.running) {
			continue;
		}
		place(kWaveAreas, 14, w);
		if (chance() > 0.9f && meets(w.rect(), view)) {
			start(w, false, now);
		}
	}
	// The fish: 1 % if shown and over neither whale (running or not: their places stay); once.
	for (Anim& f : fish_) {
		if (f.running) {
			continue;
		}
		place(kFishAreas, 14, f);
		if (chance() < 0.01f && meets(f.rect(), view) && !meets(f.rect(), whales_[1].rect()) &&
			!meets(f.rect(), whales_[0].rect())) {
			start(f, false, now);
		}
	}
	// The gull: the first running way (none: nothing); at its turn's time (a new one up to 10 s on) it stops and the
	// next way clockwise, or the one before with rand() / 32768 ≤ 0.5, starts looping; otherwise it flies 0.2 pixels.
	// (The rectangle 0x458F17 marks after a turn is the animation before the new one's, a slip with no effect here.)
	auto running_gull = [&]() {
		for (int k = 0; k < 8; ++k) {
			if (gulls_[size_t(k)].running) {
				return k;
			}
		}
		return -1;
	};
	if (now > gull_turn_at_) {
		gull_turn_at_ = now - uint32_t(int(float(rand15()) / -32768.0f * 10000.0f));
		int k = running_gull();
		if (k >= 0) {
			gulls_[size_t(k)].running = false;
			if (chance() > 0.5f) {
				k = k == 7 ? 0 : k + 1;
			} else {
				k = k == 0 ? 7 : k - 1;
			}
			start(gulls_[size_t(k)], true, now);
			gulls_[size_t(k)].x = int(gull_x_);
			gulls_[size_t(k)].y = int(gull_y_) - kWindowTop;
		}
	} else if (const int k = running_gull(); k >= 0) {
		gull_x_ += float(kGullWays[k][0]) * kGullStep;
		gull_y_ += float(kGullWays[k][1]) * kGullStep;
		gulls_[size_t(k)].x = int(gull_x_);
		gulls_[size_t(k)].y = int(gull_y_) - kWindowTop;
	}
	// The roebucks: always running, looping, at their places.
	for (size_t k = 0; k < roebucks_.size(); ++k) {
		Anim& r = roebucks_[k];
		r.x = kRoebucks[k][0];
		r.y = kRoebucks[k][1] - kWindowTop;
		if (!r.running) {
			start(r, true, now);
		}
	}
}

// @fn 0x459380 (the sea map's frame, at 0x44EBC5): the weather's slots of 0x6DD7C0. Each in use (its ship below the
// ships' count and its [+0xA], the sea map's countdown set by a ship of the player seeing it, not 0) gives its kind
// ([+0x2A88 + n]; all 0xFF first), for the kinds 0..2 their frames (48, 30, 15) and a step of 100 ms, and its place (a
// storm's 30 higher); its box (64², a storm's 60 taller) meeting the window with its step's time past asks for its
// sound (0x459527, the kind 3: the box's left top in the map, the window's top twice). Then the ice floes: for each
// town (0x6DE4B8) whose StadtDaten row's word [+0x2C] has 0x4000000, each of the 3 areas (0x66D76C) holding its
// symbol's place (the row's [+0], [+4]) gets its floe, centred on its place (0x69852C), started looping if not
// running; the floes no town asked for are stopped. That word is SituationDerStadtAmFluss, 16 bits (read into esi
// zeroed): 0x4000000 is never there and the floes are never shown, a slip; with the fixes on, the town's own frozen
// bit, its [+0x2C8] & 0x4000000 (the same offset with a 0 more: the bit the ice event sets). (The rectangles it marks
// to redraw, the viewer draws all.) Then the stepping of 0x44B630 and 0x44B970 (the paint runs both, each stepping every slot in use: the
// second does nothing more), from rand(): when [+0x29E8 + 4n] is past, a new time `now − ftol(step · frames · r /
// −4)` and the way forward when r ≤ 0.5 (r = rand() / 32767); forward at the frame 0, back at the last (clamped);
// each step a frame on or back.
void SeaMapLife::step_weather(const p3::data::SaveGame& save, SeaSounds* sounds, const SDL_Rect& view, uint32_t now) {
	const p3::data::GlobalMemory& g = save.globals;
	const uint16_t ships = g.u16(p3::data::global::kShipCount);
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
		SDL_Rect box = {x - 32, y - 32, 64, 64};
		if (kind == 0) {
			box.y -= 30;
			box.h += 60;
		}
		SDL_Rect seen;
		const bool shown = SDL_IntersectRect(&box, &view, &seen) == SDL_TRUE;
		s.kind = uint8_t(kind);
		if (kind <= 2) {
			static constexpr uint8_t kFrames[3] = {0x30, 0x1E, 0x0F};
			s.frames = kFrames[kind];
			s.step = 100;
		}
		s.x = x;
		s.y = kind == 0 ? int16_t(y - kStormRise) : y;
		if (shown && s.step_at < now && sounds) {
			// The point: the box's left top, the window's top added twice (0x459510..0x459521; the sound takes it off
			// once): 42 pixels low, a slip; in the map with the fixes on.
			sounds->play(3, uint16_t(n), seen.x, seen.y + (p3::data::fix_game_bugs() ? 0 : kWindowTop), int(kind), now);
		}
	}
	// The ice floes (0x459552..0x45977E).
	bool asked[3] = {false, false, false};
	const bool fix = p3::data::fix_game_bugs();
	const uint32_t towns = std::min<uint32_t>(g.u32(p3::data::global::kWorldTownCount), uint32_t(save.towns.size()));
	for (uint32_t i = 0; i < towns; ++i) {
		const uint32_t row = 0x6DDB90 + 0x34 * g.u8(0x6DE4B8 + i);
		const int32_t x = g.s32(row);
		const int32_t y = g.s32(row + 4);
		const uint32_t bits = fix ? save.towns[i].memory.u32(0x2C8) : uint32_t(g.u16(row + 0x2C));
		if (!(bits & kFrozen)) {
			continue;
		}
		for (size_t k = 0; k < floes_.size(); ++k) {
			const int16_t* a = kFloeAreas[k];
			if (!(y < a[3] && y > a[1] && x > a[0] && x < a[2])) {
				continue;
			}
			Anim& f = floes_[k];
			f.x = kFloePlaces[k][0] - floe_def_.w / 2;
			f.y = kFloePlaces[k][1] - floe_def_.h / 2;
			if (!f.running) {
				start(f, true, now);
			}
			asked[k] = true;
		}
	}
	for (size_t k = 0; k < floes_.size(); ++k) {
		if (!asked[k]) {
			floes_[k].running = false;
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

// @fn 0x44AB70 (the sea map's paint; its other parts in SeaMapView::draw, draw_icebergs, draw_animals, draw_storms):
// its first animations, the 10 glints, then the 3 waves, those running.
void SeaMapLife::draw_under(int camera_x, int camera_y) {
	const uint32_t now = now_;
	for (Anim& a : glints_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
		}
	}
	for (Anim& a : waves_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
		}
	}
}

// @fn 0x44B330 (the paint at 0x44AE38, after the waves): the chosen ships' routes. For each ship of the selection
// (0x4885A0) or its convoy's guide, the local player's and not sunk (the state 0x11): [+0x2B27] = 1 (once nothing is
// chosen the frame, 0x44DE56, has the window drawn again to take the routes away: the viewer draws each frame whole) and,
// with a route ([+0x24]) of more than one point, that ship's copy of it ([+0xA4][ship]): made when missing, by 0x448D80
// (its corners cut again) while the budget 0x6CBDDC is under 200, else copied as it is. The budget then 0, and each
// segment of the copy drawn (0x4BD680, its ends in) in the routes' colour [+0x2920] and then, a pixel to each side in
// 0x80315A8C (below and above, or right and left for a steep segment: |dy| ≥ |dx|, 0x63B1F5 = fabs), the budget 3 more
// each. So it counts the last route drawn, in this paint or an earlier one, and a long one leaves the next copy made
// with its corners as they are. Every ship chosen counts, a convoy's guide once for each of its ships chosen.
// The game frees a ship's copy when the engine tells it (0x44F940, called by 20 places, each after that ship's route
// or its convoy changed; most of them notes in the engine); here a copy keeps the route it was made from and is made
// again when the ship's route is another object (the engine makes a new one each change): the same moments, but for a
// tell with nothing changed, after which the game makes it again with the budget of then.
// The colour is 0xFF687888 (0x449959; the frame puts it back, 0x44DF0E, 0x455C57); 0xFFA6B9C7 while the mouse is over
// the route of the one ship chosen (0x44DF04..0x44E1B5, with 0x446A00; the finger on it here, light_route), which may
// be taken and bent (grab_route): the route to be, [+0xA8], is drawn then in place of every copy (the copy made all
// the same).
void SeaMapLife::draw_routes(const p3::data::SaveGame& save, const std::vector<uint16_t>& chosen, int camera_x,
	int camera_y) {
	const uint32_t kRoute = route_lit_ ? 0xFFA6B9C7 : 0xFF687888;  // [+0x2920]
	constexpr uint32_t kSide = 0x80315A8C;
	auto colour = [&](uint32_t c) {
		SDL_SetRenderDrawColor(renderer_, uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c), uint8_t(c >> 24));
	};
	SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
	const uint32_t convoys = save.convoy_count();
	for (const uint16_t c : chosen) {
		if (c >= save.ships.size()) {
			continue;
		}
		uint32_t s = c;
		if (const uint16_t convoy = save.ships[c].memory.u16(0x8); convoy < convoys && convoy < save.convoys.size()) {
			s = save.convoys[convoy].u16(0x10);
		}
		if (s >= save.ships.size()) {
			continue;
		}
		const p3::data::SavedShip& ship = save.ships[s];
		if (int(ship.owner()) != save.player || ship.status() == p3::data::kShipSunk || !ship.route ||
			ship.route->size() <= 1) {
			continue;
		}
		if (route_copies_.size() < save.ships.size()) {
			route_copies_.resize(save.ships.size());
		}
		RouteCopy& copy = route_copies_[s];
		if (copy.from != ship.route) {
			copy.from = ship.route;
			copy.points = route_budget_ < 200 ? p3::data::smooth_route(*ship.route) : *ship.route;
		}
		route_budget_ = 0;
		const std::vector<p3::data::MapPoint>& p = has_preview_ ? preview_ : copy.points;
		for (size_t k = 0; k + 1 < p.size(); ++k) {
			const int x1 = p[k].x - camera_x;
			const int y1 = p[k].y - camera_y;
			const int x2 = p[k + 1].x - camera_x;
			const int y2 = p[k + 1].y - camera_y;
			colour(kRoute);
			SDL_RenderDrawLine(renderer_, x1, y1, x2, y2);
			colour(kSide);
			if (std::abs(y2 - y1) >= std::abs(x2 - x1)) {
				SDL_RenderDrawLine(renderer_, x1 + 1, y1, x2 + 1, y2);
				SDL_RenderDrawLine(renderer_, x1 - 1, y1, x2 - 1, y2);
			} else {
				SDL_RenderDrawLine(renderer_, x1, y1 + 1, x2, y2 + 1);
				SDL_RenderDrawLine(renderer_, x1, y1 - 1, x2, y2 - 1);
			}
			route_budget_ += 3;
		}
	}
}

namespace {

// The town table's row of the town t (StadtDaten: 0x6DDB90 + 0x34 · 0x6DE4B8[t], in the globals).
uint32_t town_row(const p3::data::GlobalMemory& g, uint32_t t) {
	return 0x6DDB90 + 0x34 * uint32_t(g.u8(0x6DE4B8 + t));
}

// Whether (x, y) is inside the river area k (0x66D76C, the floes': the edges out).
bool in_river(int k, int x, int y) {
	const int16_t* a = kFloeAreas[k];
	return y < a[3] && x > a[0] && x < a[2] && y > a[1];
}

// MSVC's __ftol (0x639C28): truncated; NaN or out of range 0x80000000.
int32_t ftol(double v) {
	return v > -2147483649.0 && v < 2147483648.0 ? int32_t(v) : INT32_MIN;
}

// @fn 0x446A00 (on the navigation object; the game's `room` 2): whether the map point (px, py) is on the route from its
// point `from` (the ship's [+0x34] less 1) on. For each segment, along its longer axis (|dy| < |dx|: x; else y, with
// fabs 0x63B1F5) the point's place t from the segment's start (0 to 1, as floats) and the other coordinate there
// (rounded): the point within `room` of it. On the first segment, only past the ship (s, the ship's place): not when
// the ship is farther from that segment's start than the point.
bool on_route(const std::vector<p3::data::MapPoint>& route, size_t from, int px, int py, int sx, int sy, int room) {
	for (size_t k = from; k + 1 < route.size(); ++k) {
		const int xk = route[k].x;
		const int yk = route[k].y;
		const float dx = float(route[k + 1].x - xk);
		const float dy = float(route[k + 1].y - yk);
		bool hit = false;
		if (dx == 0.0f && dy == 0.0f) {
			hit = false;  // (The game's line there is NaN: no point is on it.)
		} else if (std::fabs(double(dy)) < std::fabs(double(dx))) {
			const float t = float(double(float(px - xk)) / double(dx));
			const int64_t line = ftol(double(t) * double(dy) + double(float(yk)) + 0.5);
			hit = py >= line - room && py <= line + room && t >= 0.0f && t <= 1.0f;
		} else {
			const float t = float(double(float(py - yk)) / double(dy));
			const int64_t line = ftol(double(t) * double(dx) + double(float(xk)) + 0.5);
			hit = px >= line - room && px <= line + room && t >= 0.0f && t <= 1.0f;
		}
		if (hit && k == from) {
			const int ship = (xk - sx) * (xk - sx) + (yk - sy) * (yk - sy);
			const int point = (xk - px) * (xk - px) + (yk - py) * (yk - py);
			hit = ship <= point;
		}
		if (hit) {
			return true;
		}
	}
	return false;
}

// The largest type ([+0xE]) of the ship and its convoy's ships (0x451F6A..0x451FD0).
int convoy_type(const p3::data::SaveGame& save, const p3::data::SavedShip& ship) {
	int type = ship.memory.u8(0xE);
	const uint16_t convoy = ship.memory.u16(0x8);
	if (convoy < save.convoy_count() && convoy < save.convoys.size()) {
		const uint32_t ships = std::min<uint32_t>(save.globals.u16(p3::data::global::kShipCount),
			uint32_t(save.ships.size()));
		int guard = 0;
		for (uint32_t s = save.convoys[convoy].u16(0xA); s < ships && guard < 0x400; s = save.ships[s].memory.u16(0x6)) {
			type = std::max(type, int(save.ships[s].memory.u8(0xE)));
			++guard;
		}
	}
	return type;
}

}  // namespace

bool SeaMapLife::on_water(const p3::data::NavData& nav, int x, int y) {
	return water_at(&nav, int16_t(x - kMapBorder), int16_t(y - kMapBorder));
}

// The small ships (types 0 and 1) anywhere; the others not in the 3 river areas (0x66D76C: the Rhine's, the Vistula's
// and Novgorod's river), but at a town there (0x446D50) whose StadtDaten row's byte [+0x2F] is 0.
bool SeaMapLife::point_for_type(const p3::data::SaveGame& save, const p3::data::Sailing& sailing, int x, int y,
	int type) {
	const int town = sailing.town_at({int16_t(x), int16_t(y)});
	if (type <= 1) {
		return true;
	}
	const p3::data::GlobalMemory& g = save.globals;
	const uint32_t towns = g.u32(p3::data::global::kWorldTownCount);
	for (int k = 0; k < 3; ++k) {
		if (!in_river(k, x, y)) {
			continue;
		}
		if (town < 0 || uint32_t(town) >= towns || g.u8(town_row(g, uint32_t(town)) + 0x2F) != 0) {
			return false;
		}
	}
	return true;
}

// At a town (0x446D50): its StadtDaten row's word [+0x2C] without 0x4000000. Elsewhere: not in a river area (0x66D76C)
// holding the symbol of a town so marked. The word is SituationDerStadtAmFluss (16 bits): never marked, the slip of
// the ice floes (part 11, batch 4); with the fixes, as theirs, the town's own frozen bit [+0x2C8] (the roadmap's
// «Corregidos con el ajuste»).
bool SeaMapLife::point_not_frozen(const p3::data::SaveGame& save, const p3::data::Sailing& sailing, int x, int y) {
	const p3::data::GlobalMemory& g = save.globals;
	const uint32_t towns = std::min<uint32_t>(g.u32(p3::data::global::kWorldTownCount), uint32_t(save.towns.size()));
	const bool fix = p3::data::fix_game_bugs();
	auto frozen = [&](uint32_t t) {
		const uint32_t bits = fix ? save.towns[t].memory.u32(0x2C8) : uint32_t(g.u16(town_row(g, t) + 0x2C));
		return (bits & kFrozen) != 0;
	};
	const int town = sailing.town_at({int16_t(x), int16_t(y)});
	if (town >= 0 && uint32_t(town) < towns) {
		return !frozen(uint32_t(town));
	}
	for (int k = 0; k < 3; ++k) {
		if (!in_river(k, x, y)) {
			continue;
		}
		for (uint32_t t = 0; t < towns; ++t) {
			if (frozen(t) && in_river(k, g.s32(town_row(g, t)), g.s32(town_row(g, t) + 4))) {
				return false;
			}
		}
	}
	return true;
}

// The tests of the mouse handler's left button down (0x449C57..0x449EB2, not adding points: [+0x2B1E] 0) and of the
// frame's colour (0x44DF04..0x44E1B5): 0x4885A0's count 1, a ship of the local player in it ([esp+0x13]), its [+0x30] not 0, no box dragged
// ([+0x98] −1), its route [+0x24], the point not on its picture (its frame's pixel; the box here, for the finger) and
// 0x446A00 from its [+0x34] − 1.
int SeaMapLife::route_ship_at(const p3::data::SaveGame& save, const std::vector<uint16_t>& chosen, int x, int y,
	int room) {
	if (chosen.size() != 1 || chosen[0] >= save.ships.size()) {
		return -1;
	}
	const p3::data::SavedShip& ship = save.ships[chosen[0]];
	if (int(ship.owner()) != save.player || ship.speed() == 0 || !ship.route) {
		return -1;
	}
	const int sx = ship.x() >> 16;
	const int sy = ship.y() >> 16;
	if (std::abs(x - sx) <= 26 && std::abs(y - sy) <= 28) {
		return -1;
	}
	const size_t from = ship.route_index() > 0 ? size_t(ship.route_index() - 1) : 0;
	return on_route(*ship.route, from, x, y, sx, sy, room) ? int(chosen[0]) : -1;
}

void SeaMapLife::grab_route(const p3::data::SaveGame& save, const p3::data::Sailing& sailing, int ship, int x, int y,
	uint32_t now) {
	dragging_ = true;
	drag_ship_ = ship;
	grab_ = {-1, -1};
	// The point found by an earlier drag stays (0x6CBDD0 is cleared only once a point passes the checks below): let go
	// with every point refused, the game sails through that one. With the fixes, cleared.
	if (p3::data::fix_game_bugs()) {
		bend_ = {0, 0};
	}
	bend_route(save, sailing, x, y, now);
}

// @fn 0x451EB0 (the drag on; its point the mouse's, here the finger's), each 100 ms (0x44EB8D, [+0x2914]): with the
// largest type of the ship's convoy, nothing if the point is refused (0x45BCF0, 0x45BDC0). The first time, the drag
// point [+0x28F8] there or, off the water (0x4474D0, the point less 68), at the first water in the squares around it
// 1 to 9 pixels out (column by column); none, no drag point. Then the point the route goes through: the finger's if
// within 50 pixels of the drag point and on water; else along the line from the drag point to it, from 50 pixels out
// back towards the drag point a 50th at a time, the first on water (each checked as above: one refused, nothing).
// On water, the route to be [+0xA8] (0x445010 through the ship's place, that point and the old route's last point)
// and the point kept (0x6CBDD0); off it, the point cleared and the route to be left as it was.
void SeaMapLife::bend_route(const p3::data::SaveGame& save, const p3::data::Sailing& sailing, int x, int y,
	uint32_t now) {
	drag_at_ = now;
	if (drag_ship_ < 0 || size_t(drag_ship_) >= save.ships.size()) {
		return;
	}
	const p3::data::SavedShip& ship = save.ships[size_t(drag_ship_)];
	const p3::data::NavData* nav = &sailing.nav();
	auto water = [&](int px, int py) { return water_at(nav, int16_t(px - kMapBorder), int16_t(py - kMapBorder)); };
	const int type = convoy_type(save, ship);
	auto allowed = [&](int px, int py) {
		return point_for_type(save, sailing, px, py, type) && point_not_frozen(save, sailing, px, py);
	};
	bool wet = water(x, y);  // [esp+0x17]
	if (!allowed(x, y)) {
		return;
	}
	int px = x;  // [esp+0x40]
	int py = y;  // [esp+0x42]
	if (grab_.x == -1) {
		grab_ = {int16_t(x), int16_t(y)};
		if (!wet) {
			bool found = false;
			for (int r = 1; r < 10 && !found; ++r) {
				for (int ox = -r; ox <= r && !found; ++ox) {
					for (int oy = -r; oy <= r && !found; ++oy) {
						if (water(x + ox, y + oy)) {
							grab_ = {int16_t(x + ox), int16_t(y + oy)};
							found = true;
						}
					}
				}
			}
			if (!found) {
				grab_ = {-1, -1};
				return;
			}
		}
	}
	const int adx = std::abs(grab_.x - px);
	const int ady = std::abs(grab_.y - py);
	const int d2 = adx * adx + ady * ady;
	if (d2 > 2500 || !wet) {
		const double dist = std::sqrt(double(d2));
		int ax = 50 * adx;
		int ay = 50 * ady;
		for (int n = 50;;) {
			const int rx = dist > 0.0 ? ftol(double(ax) / dist + 0.5) : 0;
			px = int16_t(grab_.x < px ? grab_.x + rx : grab_.x - rx);
			const int ry = dist > 0.0 ? ftol(double(ay) / dist + 0.5) : 0;
			py = int16_t(grab_.y < py ? grab_.y + ry : grab_.y - ry);
			wet = water(px, py);
			if (!allowed(px, py)) {
				return;
			}
			if (wet || --n <= -1) {
				break;
			}
			ax -= adx;
			ay -= ady;
		}
	}
	bend_ = {0, 0};
	if (!wet) {
		return;
	}
	has_preview_ = false;
	preview_.clear();
	if (!ship.route || ship.route->empty()) {
		return;
	}
	const p3::data::MapPoint points[3] = {{int16_t(ship.x() >> 16), int16_t(ship.y() >> 16)},
		{int16_t(px), int16_t(py)}, ship.route->back()};
	bend_ = points[1];
	has_preview_ = true;
	p3::data::MapPoint failed;
	if (!nav->route_through(points, 3, preview_, failed)) {
		preview_.clear();
	}
}

// @fn 0x451EB0 let go ([+0x2B23] 0; 0x449F4B, 0x4538D5): the selection's ship with its [+0x30] above 0 and a point
// kept (0x6CBDD0 and 0x6CBDD2 not 0): the four operations 0x0B (0x4524CD..0x4525B3: the steps 0, 1, 2 with its place,
// the point and its route's last point, then −1); the route to be freed, no drag point.
bool SeaMapLife::let_go_route(const p3::data::SaveGame& save, int& ship, p3::data::MapPoint points[3]) {
	bool sail = false;
	if (dragging_ && drag_ship_ >= 0 && size_t(drag_ship_) < save.ships.size()) {
		const p3::data::SavedShip& s = save.ships[size_t(drag_ship_)];
		if (s.speed() > 0 && bend_.x != 0 && bend_.y != 0 && s.route && !s.route->empty()) {
			ship = drag_ship_;
			points[0] = {int16_t(s.x() >> 16), int16_t(s.y() >> 16)};
			points[1] = bend_;
			points[2] = s.route->back();
			sail = true;
		}
	}
	drop_route();
	return sail;
}

void SeaMapLife::drop_route() {
	dragging_ = false;
	grab_ = {-1, -1};
	has_preview_ = false;
	preview_.clear();
}

// The paint at 0x44ACE5..0x44AD86: while dragging, DragPointID's picture (TEX30022, DragPoint.bmp: a circle of 100
// pixels, the 50 the point may go) in white at the alpha 0x64, centred on the drag point.
void SeaMapLife::draw_drag_point(int camera_x, int camera_y) {
	if (!dragging_ || grab_.x == -1) {
		return;
	}
	SDL_Rect f;
	SDL_Texture* t = tex_frame(drag_point_tex_, 0, f);
	if (!t) {
		return;
	}
	SDL_SetTextureAlphaMod(t, 0x64);
	const SDL_Rect dst = {grab_.x - f.w / 2 - camera_x, grab_.y - f.h / 2 - camera_y, f.w, f.h};
	SDL_RenderCopy(renderer_, t, &f, &dst);
	SDL_SetTextureAlphaMod(t, 0xFF);
}

// The paint (0x44AB70) after the ships: the 2 whales, the 3 ice floes, the 4 fish, the first running way of the gull,
// the 2 roebucks, those running.
void SeaMapLife::draw_animals(int camera_x, int camera_y) {
	const uint32_t now = now_;
	for (Anim& a : whales_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
		}
	}
	for (Anim& a : floes_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
		}
	}
	for (Anim& a : fish_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
		}
	}
	for (Anim& a : gulls_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
			break;
		}
	}
	for (Anim& a : roebucks_) {
		if (a.running) {
			draw_anim(a, camera_x, camera_y, now);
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
