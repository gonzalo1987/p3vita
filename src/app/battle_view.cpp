#include "battle_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "p3data/port_scene.hpp"
#include "p3data/game_options.hpp"
#include "p3data/aim.hpp"
#include "p3data/battle/battles.hpp"
#include "p3data/battle/battle_math.hpp"
#include "p3data/image.hpp"
#include "p3data/sound.hpp"
#include "p3data/game_memory.hpp"
#include "town_minimap.hpp"

namespace p3::app {

using p3::data::BattleGraph;
using p3::data::CprEntry;
using p3::data::Image;
using p3::data::LcrAnim;
using p3::data::LcrFrame;
using p3::data::SaveGame;
using BattleEffect = p3::data::Sailing::BattleEffect;

namespace {

constexpr int kWaterWidth = 102;  // The water's 3 × 3 tiles repeat every 102 × 66 pixels.
constexpr int kWaterHeight = 66;
constexpr uint32_t kWaterFrameMs = 150;  // The water's frames (a guess: the game's town view animates them).
constexpr Uint8 kShadowAlpha = 110;
constexpr size_t kMaxEffects = 400;

// The effects' animations (the creatures of class 0x12 the battle code asks for).
constexpr char kSplash[] = "iso/lcr/fontain_a.lcr";  // 0x12/0, a ball landing in the water (0x603347).
// 0x12/0xC0, a sunk ship's wreck's pieces (0x620883), one of four at random (0x57A150), flat in the water's list.
constexpr const char* kFlotsam[4] = {"iso/lcr/treib_a.lcr", "iso/lcr/treib_b.lcr", "iso/lcr/treib_c.lcr",
	"iso/lcr/treib_d.lcr"};
constexpr char kPuff[] = "iso/lcr/rauch_a.lcr";  // 0x12/0x20, a ball hitting a ship (0x6036F4).
constexpr char kExplosion[] = "iso/lcr/waffenex.lcr";  // 0x12/0x11, a hit of result 2 (0x603656).
constexpr char kBurning[] = "iso/lcr/brandrauch.lcr";  // 0x12/0x24, a burning or sinking ship's smoke.
// 0x12/0x21, a gun's smoke, and 0x12/0x25, a heavy gun's fire (0x602D3B), in 16 directions; three of each.
constexpr const char* kGunSmoke[3] = {"iso/lcr/kanonenqualm.lcr", "iso/lcr/kanonenqualm_b.lcr",
	"iso/lcr/kanonenqualm_c.lcr"};
constexpr const char* kGunFire[3] = {"iso/lcr/KanoneFeuer.lcr", "iso/lcr/KanoneFeuer2.lcr", "iso/lcr/KanoneFeuer3.lcr"};
// A town battle's: a tower's fire (0x12/0xB0 at levels 1 and 2, 0x601BC6: `feuer_klein`, `feuer_mittel`; the game
// has a third, `feuer`, for the town's fires) and a tower falling (0x12/0x30, 0x6014EE).
constexpr const char* kTowerFire[2] = {"iso/lcr/feuer_klein.lcr", "iso/lcr/feuer_mittel.lcr"};
constexpr char kTowerFall[] = "iso/lcr/schiffsexplosion.lcr";
// A ship's pennant (class 0x1E, 0x56CA0B; 32 directions of 5 frames at 7 a second).
constexpr char kPennant[] = "iso/lcr/faehnchen.lcr";
// The splinters' pictures (class 0x13: `brocken_a.lcr`, `brocken_b.lcr`; their head has another layout, so the
// viewer takes the pictures' 8 cells of 16 · 16, a piece turning, at their 15 frames a second).
constexpr const char* kSplinterImages[2] = {"images/creatures/_X_p_brocken_a.aim", "images/creatures/_X_p_brocken_b.aim"};
constexpr int kSplinterSize = 16;
constexpr int kSplinterFrames = 8;
constexpr uint32_t kSplinterFps = 15;
constexpr size_t kMaxSplinters = 300;
// A sinking ship's parts (0x12/4..7 the upper one with its shadow, 0x12/0x40..0x43 the lower one; by type), in
// 8 directions (the game's variant (d + 16) >> 5 & 7, plus 1: north, then clockwise).
std::string sinking_path(int type, bool upper, int dir8) {
	static constexpr const char* kDirs[8] = {"n", "no", "o", "so", "s", "sw", "w", "nw"};
	static constexpr const char* kUpper[4] = {"schniggeoben", "kraieroben", "koggesinktoben", "holksinktoben"};
	static constexpr const char* kLower[4] = {"schniggeunten", "kraierunten", "koggesinktunten", "holksinktunten"};
	return std::string("iso/lcr/") + (upper ? kUpper : kLower)[type & 3] + kDirs[dir8 & 7] + ".lcr";
}

// The ships of a battle's scene: [+0x4] their pointers, [+0x14] how many.
template <class F>
void for_each_ship(const BattleGraph& g, size_t b, F f) {
	const int list = g.ptr(b, 0x4);
	if (list < 0) {
		return;
	}
	const size_t n = g.get<uint16_t>(b, 0x14);
	for (size_t i = 0; i < n; ++i) {
		const int e = g.ptr(size_t(list), 4 * i);
		if (e >= 0) {
			f(size_t(e));
		}
	}
}

// @fn 0x56E000: the hull state shown: with the damage looks (*0x6C4010: P2.cfg's DETAILS from 2, 0x59A075), the hull in
// percent, one less unless 0, at most 99, 3 − that / 25; without them 0.
int hull_state(const p3::data::SavedShip& ship) {
	if (p3::data::game_options().details < 2) {
		return 0;
	}
	const int32_t max = ship.max_health();
	int p = max > 0 ? int(int64_t(ship.health()) * 100 / max) : 0;
	if (p != 0) {
		--p;
	}
	p = std::clamp(p, 0, 99);
	return 3 - p / 25;
}

// The sine of a direction in 256ths of a turn, as a float.
float sine256(int d) {
	return float(std::sin(double(d & 0xFF) * 3.14159265358979 / 128.0));
}

}  // namespace

BattleView::BattleView(SDL_Renderer* renderer, const p3::data::CprArchive& archive, const p3::data::TileSet& tiles)
	: renderer_(renderer), archive_(archive), tiles_(tiles), ripples_(renderer) {
	for (const auto& [id, tile] : tiles_) {
		tile_ids_[id] = &tile;
		if (tile.cols > 1 && (tile.type == 0x12 || tile.type == 0x13)) {
			(tile.type == 0x12 ? rock_tiles_ : islet_tiles_).push_back(&tile);
		}
	}
	auto by_id = [](const p3::data::TileDef* a, const p3::data::TileDef* b) { return a->id < b->id; };
	std::sort(rock_tiles_.begin(), rock_tiles_.end(), by_id);
	std::sort(islet_tiles_.begin(), islet_tiles_.end(), by_id);
}

BattleView::~BattleView() {
	clear();
}

bool BattleView::at_town(const SaveGame& save, size_t battle) {
	return save.battles.get<uint32_t>(battle, 0) == p3::data::Sailing::kTownBattleVtable;
}

void BattleView::clear() {
	for (auto& [path, t] : textures_) {
		if (t) {
			SDL_DestroyTexture(t);
		}
	}
	textures_.clear();
	for (SDL_Texture*& t : water_) {
		if (t) {
			SDL_DestroyTexture(t);
		}
		t = nullptr;
	}
	anims_.clear();
	queue_.clear();
	ball_ = nullptr;
	arrow_ = nullptr;
	pinned_.clear();
	hits_.clear();
	order_marked_ = false;
	cloud_looks_.clear();
	cloud_images_.clear();
	clouds_.clear();
	effects_.clear();
	sinking_.clear();
	burning_.clear();
	towers_ = {};
	splinter_images_.fill(nullptr);
	splinters_.clear();
	ripples_.reset();
	game_ripples_.clear();
	ripple_points_.clear();
	ripple_drops_.clear();
	flashes_.clear();
	order_lines_.clear();
	line_alpha_ = 0;
	line_fading_ = false;
	last_place_.clear();
	sink_frame_.clear();
	if (sea_picture_texture_) {
		SDL_DestroyTexture(sea_picture_texture_);
		sea_picture_texture_ = nullptr;
	}
	if (sea_minimap_) {
		SDL_DestroyTexture(sea_minimap_);
		sea_minimap_ = nullptr;
	}
	sea_picture_ = p3::data::Image();
	sea_battle_ = SIZE_MAX;
	sea_picture_number_ = -1;
}

uint32_t BattleView::next_random() {
	random_ = random_ * 1103515245u + 12345u;
	return (random_ >> 16) & 0x7FFF;
}

// An image of the archive as a texture, kept by its path; `magenta`: FF00FF transparent (the creatures' key).
SDL_Texture* BattleView::texture(const std::string& path, bool magenta) {
	if (auto it = textures_.find(path); it != textures_.end()) {
		return it->second;
	}
	SDL_Texture*& t = textures_[path];
	const CprEntry* entry = archive_.find(path);
	std::vector<uint8_t> data;
	Image image;
	if (!entry || !archive_.read(*entry, data)) {
		return t = nullptr;
	}
	const bool aim = path.size() > 4 && (path.compare(path.size() - 4, 4, ".aim") == 0 ||
											path.compare(path.size() - 4, 4, ".AIM") == 0);
	if (!(aim ? p3::data::decode_aim(data.data(), data.size(), image)
			  : p3::data::decode_standard_image(data.data(), data.size(), image))) {
		return t = nullptr;
	}
	if (magenta) {
		p3::data::apply_magenta_key(image);
	}
	t = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.width, image.height);
	if (t) {
		SDL_UpdateTexture(t, nullptr, image.rgba.data(), image.width * 4);
		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	}
	return t;
}

// The town view's water (iso/let g_k.let, the 9 frames g of WASSER_neu.aim, each 3 × 3 tiles k placed as
// iso/let/wasser_neu_g.lgr says): each frame as one block of 102 × 66 pixels that tiles the plane. A cell
// (x, y) of the staggered grid is (u, v) = ((2x + (y & 1) + y) / 2, (y − 2x − (y & 1)) / 2) of the diamonds;
// the group's tile k by (u − 1) mod 3, (v + 1) mod 3.
void BattleView::make_water() {
	static constexpr int kTileOf[3][3] = {{1, 8, 7}, {2, 9, 6}, {3, 4, 5}};  // [a][b]
	std::map<std::string, const p3::data::TileDef*> by_name;
	for (const auto& [id, tile] : tiles_) {
		by_name[tile.name] = &tile;
	}
	std::string atlas_path;
	if (auto it = by_name.find("1_1"); it != by_name.end()) {
		atlas_path = it->second->atlas;
	}
	Image atlas;
	std::vector<uint8_t> data;
	const CprEntry* entry = atlas_path.empty() ? nullptr : archive_.find(atlas_path);
	const bool have = entry && archive_.read(*entry, data) && p3::data::decode_aim(data.data(), data.size(), atlas);
	if (have) {
		p3::data::apply_magenta_key(atlas);
	}
	for (int g = 0; g < 9; ++g) {
		std::vector<uint8_t> block(size_t(kWaterWidth) * kWaterHeight * 4);
		for (size_t i = 0; i < block.size(); i += 4) {  // Under the tiles' seams, the water's colour.
			block[i] = 74;
			block[i + 1] = 88;
			block[i + 2] = 92;
			block[i + 3] = 255;
		}
		for (int cy = 0; cy < 6 && have; ++cy) {
			for (int cx = 0; cx < 3; ++cx) {
				const int u = (2 * cx + (cy & 1) + cy) / 2;
				const int v = (cy - 2 * cx - (cy & 1)) / 2;
				const int a = ((u - 1) % 3 + 3) % 3;
				const int b = ((v + 1) % 3 + 3) % 3;
				const auto it = by_name.find(std::to_string(g + 1) + "_" + std::to_string(kTileOf[a][b]));
				if (it == by_name.end() || it->second->slices.empty()) {
					continue;
				}
				const p3::data::TileDef& tile = *it->second;
				const p3::data::TileSlice& front = tile.slices[std::min(tile.front_slice, tile.slices.size() - 1)];
				const int left = p3::data::cell_screen_x(cx, cy) - front.x;
				const int top = p3::data::cell_screen_y(cy) + p3::data::kTileHeight - front.height - front.y;
				for (int y = 0; y < tile.height; ++y) {
					for (int x = 0; x < tile.width; ++x) {
						const int sx = tile.src_x + x;
						const int sy = tile.src_y + y;
						if (sx < 0 || sy < 0 || sx >= atlas.width || sy >= atlas.height) {
							continue;
						}
						const uint8_t* p = &atlas.rgba[(size_t(sy) * size_t(atlas.width) + size_t(sx)) * 4];
						if (p[3] < 128) {
							continue;
						}
						const int bx = ((left + x) % kWaterWidth + kWaterWidth) % kWaterWidth;
						const int by = ((top + y) % kWaterHeight + kWaterHeight) % kWaterHeight;
						std::memcpy(&block[(size_t(by) * kWaterWidth + size_t(bx)) * 4], p, 3);
					}
				}
			}
		}
		if (g == 0) {
			// The water's average colour (the game's ripples' darkening's reference, ripple_bend.hpp).
			uint64_t sum[3] = {0, 0, 0};
			for (size_t i = 0; i + 3 < block.size(); i += 4) {
				for (size_t k = 0; k < 3; ++k) {
					sum[k] += block[i + k];
				}
			}
			const uint64_t n = std::max<uint64_t>(block.size() / 4, 1);
			water_colour_ = 0xFF000000u | uint32_t(sum[0] / n) | uint32_t(sum[1] / n) << 8 | uint32_t(sum[2] / n) << 16;
		}
		water_[size_t(g)] =
			SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kWaterWidth, kWaterHeight);
		if (water_[size_t(g)]) {
			SDL_UpdateTexture(water_[size_t(g)], nullptr, block.data(), kWaterWidth * 4);
		}
	}
}

void BattleView::want(const std::string& path) {
	if (!anims_.count(path) && std::find(queue_.begin(), queue_.end(), path) == queue_.end()) {
		queue_.push_back(path);
	}
}

void BattleView::need(const SaveGame& save, size_t battle) {
	for (const char* path : {kSplash, kPuff, kExplosion, kBurning, kPennant}) {
		want(path);
	}
	for (int k = 0; k < 3; ++k) {
		want(kGunSmoke[k]);
		want(kGunFire[k]);
	}
	if (at_town(save, battle)) {
		want(kTowerFire[0]);
		want(kTowerFire[1]);
		want(kTowerFall);
	}
	const BattleGraph& g = save.battles;
	std::vector<std::string> looks;
	for_each_ship(g, battle, [&](size_t e) {
		const uint32_t index = g.get<uint32_t>(e, 0x4);
		if (index >= save.ships.size()) {
			return;
		}
		const p3::data::SavedShip& ship = save.ships[index];
		for (int s = 0; s < 5; ++s) {
			looks.push_back(p3::data::lcr_ship_path(ship.type() & 3, hull_state(ship), s));
			want(looks.back());
		}
	});
	for (const auto& [e, s] : sinking_) {
		if (s.started) {
			want(s.upper);
			want(s.lower);
		}
	}
	// The looks no ship has any more (a hull state left behind) are freed, with the images only they used: the
	// Vita's memory holds a few of them (each type's 20 would be some 35 MB).
	bool freed = false;
	for (auto it = anims_.begin(); it != anims_.end();) {
		const bool ship_look = it->first.find("_schaden") != std::string::npos;
		if (ship_look && std::find(looks.begin(), looks.end(), it->first) == looks.end()) {
			it = anims_.erase(it);
			freed = true;
		} else {
			++it;
		}
	}
	if (freed) {
		for (auto it = textures_.begin(); it != textures_.end();) {
			SDL_Texture* t = it->second;
			bool used = t == ball_ || t == arrow_ ||
				std::find(cloud_images_.begin(), cloud_images_.end(), t) != cloud_images_.end() ||
				std::find(splinter_images_.begin(), splinter_images_.end(), t) != splinter_images_.end() ||
				std::find(pinned_.begin(), pinned_.end(), t) != pinned_.end();
			for (const auto& [path, a] : anims_) {
				used = used || a->body == t || a->shadow == t;
			}
			if (!used && t) {
				SDL_DestroyTexture(t);
				it = textures_.erase(it);
			} else {
				++it;
			}
		}
	}
}

void BattleView::load_step() {
	if (!water_[0]) {
		make_water();
		ball_ = texture("images/creatures/kanonenkugel01.bmp", true);
		arrow_ = texture("images/creatures/markerpfeil01.aim", true);
		if (arrow_) {
			SDL_SetTextureColorMod(arrow_, 90, 150, 255);  // The manual's blue arrow.
		}
		// The clouds' looks (class 0x14: their reader 0x580290 keeps them in *0x6E2F2C in iso/lcr/files.lst's order).
		cloud_looks_.clear();
		cloud_images_.clear();
		std::vector<uint8_t> list;
		if (const CprEntry* entry = archive_.find("iso/lcr/files.lst"); entry && archive_.read(*entry, list)) {
			size_t begin = 0;
			for (size_t i = 0; i <= list.size(); ++i) {
				if (i < list.size() && list[i] != 0 && list[i] != '\r' && list[i] != '\n') {
					continue;
				}
				const std::string name(reinterpret_cast<const char*>(list.data()) + begin, i - begin);
				begin = i + 1;
				if (name.compare(0, 5, "wolke") != 0) {
					continue;
				}
				std::vector<uint8_t> data;
				LcrAnim look;
				const CprEntry* file = archive_.find("iso/lcr/" + name);
				if (file && archive_.read(*file, data) && p3::data::parse_lcr(data.data(), data.size(), look) &&
					look.kind == 0x14 && !look.directions.empty() && !look.directions[0].empty()) {
					cloud_images_.push_back(texture(look.image, look.key == 0xFFFF00FFu));
					cloud_looks_.push_back(std::move(look));
				}
			}
		}
		for (size_t i = 0; i < splinter_images_.size(); ++i) {
			splinter_images_[i] = texture(kSplinterImages[i], true);
		}
		// Where each type's pennant goes (0x56B052): the points of its look of hull state 0 and sails 0 less that
		// look's anchor in each direction; the same for every look of the type.
		for (int type = 0; type < 4; ++type) {
			pennant_offsets_[size_t(type)].clear();
			const CprEntry* entry = archive_.find(p3::data::lcr_ship_path(type, 0, 0));
			std::vector<uint8_t> data;
			LcrAnim look;
			if (!entry || !archive_.read(*entry, data) || !p3::data::parse_lcr(data.data(), data.size(), look)) {
				continue;
			}
			for (size_t d = 0; d < look.pennant.size() && d < look.directions.size(); ++d) {
				const LcrFrame* f = look.directions[d].empty() ? nullptr : &look.directions[d][0];
				pennant_offsets_[size_t(type)].push_back(
					f ? SDL_Point{look.pennant[d].x - f->anchor_x, look.pennant[d].y - f->anchor_y} : SDL_Point{0, 0});
			}
		}
		return;
	}
	if (queue_.empty()) {
		return;
	}
	const std::string path = queue_.front();
	queue_.erase(queue_.begin());
	auto a = std::make_unique<Anim>();
	const CprEntry* entry = archive_.find(path);
	std::vector<uint8_t> data;
	if (entry && archive_.read(*entry, data) && p3::data::parse_lcr(data.data(), data.size(), a->lcr)) {
		const bool magenta = a->lcr.key == 0xFFFF00FFu;
		a->body = texture(a->lcr.image, magenta);
		if (a->body && a->lcr.key == 0xFF000000u) {
			SDL_SetTextureBlendMode(a->body, SDL_BLENDMODE_ADD);  // Black is nothing: a fire's or explosion's light.
		}
		if (!a->lcr.shadow_image.empty()) {
			a->shadow = texture(a->lcr.shadow_image, magenta);
			if (a->shadow) {
				SDL_SetTextureColorMod(a->shadow, 0, 0, 0);
				SDL_SetTextureAlphaMod(a->shadow, kShadowAlpha);
			}
		}
	}
	anims_[path] = std::move(a);
}

const BattleView::Anim* BattleView::anim(const std::string& path) const {
	const auto it = anims_.find(path);
	return it != anims_.end() && it->second->body && !it->second->lcr.directions.empty() ? it->second.get() : nullptr;
}

// The look to draw: the one wanted, else (while it loads) the same type's nearest hull state with those sails.
const BattleView::Anim* BattleView::ship_look(int type, int hull, int sails) const {
	for (int d = 0; d < 4; ++d) {
		for (int h : {hull - d, hull + d}) {
			if (h >= 0 && h <= 3) {
				if (const Anim* a = anim(p3::data::lcr_ship_path(type, h, sails))) {
					return a;
				}
			}
		}
	}
	return nullptr;
}

void BattleView::spawn(const std::string& path, int dir, float x, float y, uint32_t now, float vx, float vy,
	Uint8 alpha, Uint8 grey) {
	if (effects_.size() >= kMaxEffects) {
		return;
	}
	Effect e;
	e.anim = path;
	e.dir = dir;
	e.x = x;
	e.y = y;
	e.vx = vx;
	e.vy = vy;
	e.start = now;
	e.alpha = alpha;
	e.grey = grey;
	effects_.push_back(e);
}

// A puff of the burning smoke (0x12/0x24) about (x, y), within 10 each way (the game's rand() % 20 − 10, the y's by
// 11 / 17 as the battle's places), drifting with the battle's wind as the game's sprite (its [+0x40] (sine · strength +
// 500) / 1000 and [+0x44] (500 − cosine · strength) / 1000 in 16.16 pixels a ms, the wind [+0x670] and its strength
// [+0x671]: 0x620DB3..0x620E8F, 0x601A09..), in the grey `grey` (its [+0x30], set after it is made: 0x579D66 draws a
// smoke under 0xFF in that grey, opaque) and `lift` pixels higher (its number's third byte, [+0x2E], by 0x57A2D7: the
// towers' 0x400024 64).
void BattleView::smoke(const SaveGame& save, size_t battle, float x, float y, uint32_t now, Uint8 grey, int lift) {
	const BattleGraph& g = save.battles;
	const uint32_t dir = g.get<uint8_t>(battle, 0x670);
	const int32_t strength = g.get<uint8_t>(battle, 0x671);
	const float vx = float((p3::data::battle_math::sine(dir) * strength + 500) / 1000) * 1000.0f / 65536.0f;
	const float vy = float((500 - p3::data::battle_math::cosine(dir) * strength) / 1000) * 1000.0f / 65536.0f;
	const float dy = float(int(next_random() % 20) - 10) * 11.0f / 17.0f;
	const float dx = float(int(next_random() % 20) - 10);
	spawn(kBurning, 0, x + dx, y + dy - float(lift), now, vx, vy, 255, grey);
}

void BattleView::add_effects(const SaveGame& save, size_t battle, const std::vector<BattleEffect>& effects,
	uint32_t now, const BattleTownLayer* town) {
	const uint16_t slot = save.battles.get<uint16_t>(battle, 0x662);
	for (const BattleEffect& e : effects) {
		if (e.slot != slot) {
			continue;
		}
		const float x = float(e.x);
		const float y = float(screen_y(e.y));
		switch (e.kind) {
		case BattleEffect::Shot:
			spawn(e.heavy ? kGunFire[next_random() % 3] : kGunSmoke[next_random() % 3], ((e.dir + 8) & 0xF0) >> 4, x, y,
				now);
			break;
		case BattleEffect::Splash:
			// 0x60329B: on a cell of the water or a sand bank a splash, on anything else a puff (0x12/0x20).
			if (!town || !town->splash || town->splash(int(x), int(y))) {
				spawn(kSplash, 0, x, y, now);
				// (0x57A363: the splash, 0x12/0, drops four ripples, at its pixel and left, up and up-left of it.)
				const int px = int(x);
				const int py = int(y);
				for (const std::array<int, 2>& at :
					{std::array<int, 2>{px, py}, {px - 1, py}, {px, py - 1}, {px - 1, py - 1}}) {
					ripple_drops_.push_back(at);
				}
			} else {
				spawn(kPuff, 0, x, y, now);
			}
			break;
		case BattleEffect::Hit:
			spawn(e.result == 2 ? kExplosion : kPuff, 0, x, y, now);
			add_splinters(x, y, e.puffs, now);
			break;
		case BattleEffect::TowerHit:
			if (e.x >= 0) {  // Off the area (0xFFFF) once the hit made it fall: the game's puff is out of sight.
				spawn(kPuff, 0, x, y, now);
				add_splinters(x, y, e.puffs, now);
			}
			break;
		case BattleEffect::TowerFall:
			spawn(kTowerFall, 0, x, y, now);
			break;
		}
	}
}

// A frame of an animation with its anchor at (x, y) on the screen (and its shadow first, if asked).
void BattleView::draw_frame(const Anim& a, int dir, int frame, int x, int y, Uint8 alpha, bool shadow,
	Uint8 grey) const {
	const std::vector<LcrFrame>& frames = a.lcr.directions[size_t(dir) % a.lcr.directions.size()];
	if (frames.empty()) {
		return;
	}
	const LcrFrame& f = frames[size_t(frame) % frames.size()];
	if (shadow) {
		if (a.shadow && f.shadowed) {
			const SDL_Rect src = {f.shadow.x, f.shadow.y, f.shadow.w, f.shadow.h};
			const SDL_Rect dst = {x + f.shadow_x - f.anchor_x, y + f.shadow_y - f.anchor_y, f.shadow.w, f.shadow.h};
			SDL_RenderCopy(renderer_, a.shadow, &src, &dst);
		}
		return;
	}
	const SDL_Rect src = {f.body.x, f.body.y, f.body.w, f.body.h};
	const SDL_Rect dst = {x - (f.anchor_x - f.body.x), y - (f.anchor_y - f.body.y), f.body.w, f.body.h};
	if (alpha != 255) {
		SDL_SetTextureAlphaMod(a.body, alpha);
	}
	if (grey != 255) {
		SDL_SetTextureColorMod(a.body, grey, grey, grey);
	}
	SDL_RenderCopy(renderer_, a.body, &src, &dst);
	if (alpha != 255) {
		SDL_SetTextureAlphaMod(a.body, 255);
	}
	if (grey != 255) {
		SDL_SetTextureColorMod(a.body, 255, 255, 255);
	}
}

// A tile with its front cell (x, y) of the town view's grid, as the town view draws it.
void BattleView::draw_tile(const p3::data::TileDef* tile, int x, int y, int camera_x, int camera_y, int top) {
	if (!tile || tile->slices.empty()) {
		return;
	}
	SDL_Texture* t = texture(tile->atlas, true);
	if (!t) {
		return;
	}
	if (std::find(pinned_.begin(), pinned_.end(), t) == pinned_.end()) {
		pinned_.push_back(t);
	}
	const p3::data::TileSlice& front = tile->slices[std::min(tile->front_slice, tile->slices.size() - 1)];
	const SDL_Rect src = {tile->src_x, tile->src_y, tile->width, tile->height};
	const SDL_Rect dst = {p3::data::cell_screen_x(x, y) - front.x - camera_x,
		top + p3::data::cell_screen_y(y) + p3::data::kTileHeight - front.height - front.y - camera_y, tile->width,
		tile->height};
	SDL_RenderCopy(renderer_, t, &src, &dst);
}

void BattleView::draw_reefs(const SaveGame& save, size_t battle, int camera_x, int camera_y, int top, int view_width,
	int view_height) {
	const BattleGraph& g = save.battles;
	auto pick = pick_reef;
	auto visible = [&](int x, int y, int w, int h) {
		const int c = 2 * x + (y & 1);
		const int x0 = (c - w + 1) * 17 - camera_x, x1 = (c + h + 1) * 17 - camera_x;
		const int y0 = top + (y - w - h - 4) * 11 - camera_y, y1 = top + (y + 2) * 11 - camera_y;
		return x1 >= 0 && x0 <= view_width && y1 >= top && y0 <= top + view_height;
	};
	// The ground first (the sand banks, the reefs' feet), the view's picture over it (the ground's pass, 0x591335), then
	// the reefs.
	for (int pass = 0; pass < 3; ++pass) {
		if (pass == 2) {
			draw_sea_picture(camera_x, camera_y, top, view_width, view_height);
		}
		const size_t base = pass == 0 ? 0x672 : 0x872;
		for (int k = 0; k < 0x40; ++k) {
			const int x = g.get<int16_t>(battle, base + 8 * size_t(k));
			if (x < 0) {
				continue;
			}
			const int y = g.get<int16_t>(battle, base + 8 * size_t(k) + 2);
			const int w = g.get<int16_t>(battle, base + 8 * size_t(k) + 4);
			const int h = g.get<int16_t>(battle, base + 8 * size_t(k) + 6);
			if (!visible(x, y, w, h)) {
				continue;
			}
			if (pass == 0) {
				draw_tile(pick(islet_tiles_, w, h, x, y), x, y, camera_x, camera_y, top);
				continue;
			}
			const p3::data::TileDef* rock = pick(rock_tiles_, w, h, x, y);
			if (pass == 1 && rock && rock->params.size() > 1) {
				const auto ground = tile_ids_.find(uint16_t(rock->params[1]));
				if (ground != tile_ids_.end()) {
					draw_tile(ground->second, x, y, camera_x, camera_y, top);
				}
			} else if (pass == 2) {
				draw_tile(rock, x, y, camera_x, camera_y, top);
			}
		}
	}
}

// The battle's minimap as the game's town minimap «CTownMap» (0x59C590): its image made from the town view's map
// (0x59CEB0, 0x59CA00): at sea the battle's view's (update_sea: the water, the reefs grey and the sand banks yellow under
// its picture 201..205; boxes for them until it is made), at a town or a nest the town view's of its battle map; the
// view's frame added in grey (draw_minimap_frame); each object a 3 · 3 dot of its colour [+0x34] (the ships': the
// local player's 0xFF0000FF, a pirate's in the state 0x12 0xFF282828, another human's 0xFFFF0000, else white:
// 0x56C75C..).
void BattleView::draw_minimap(const SaveGame& save, size_t battle, const SDL_Rect& rect, const SDL_Rect& camera,
	SDL_Texture* town) const {
	const BattleGraph& g = save.battles;
	const double sx = double(rect.w) / width(save, battle);
	const double sy = double(rect.h) / height(save, battle);
	SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
	SDL_SetRenderDrawColor(renderer_, 0x22, 0x61, 0x92, 255);
	SDL_RenderFillRect(renderer_, &rect);
	if (!town && sea_battle_ == battle) {
		town = sea_minimap_;  // The battle at sea's view's (update_sea).
	}
	if (town) {
		SDL_RenderCopy(renderer_, town, nullptr, &rect);  // The battle map's (the town view's area, whole).
	}
	for (const size_t base : {size_t(0x672), size_t(0x872)}) {
		if (town) {
			break;  // (Without the view's minimap yet: the reefs and banks as boxes.)
		}
		if (base == 0x672) {
			SDL_SetRenderDrawColor(renderer_, 0xFF, 0xFF, 0x00, 255);  // The sand banks.
		} else {
			SDL_SetRenderDrawColor(renderer_, 0x82, 0x82, 0x82, 255);  // The reefs.
		}
		for (int k = 0; k < 0x40; ++k) {
			const int x = g.get<int16_t>(battle, base + 8 * size_t(k));
			if (x < 0) {
				continue;
			}
			const int y = g.get<int16_t>(battle, base + 8 * size_t(k) + 2);
			const int w = g.get<int16_t>(battle, base + 8 * size_t(k) + 4);
			const int h = g.get<int16_t>(battle, base + 8 * size_t(k) + 6);
			const int c = 2 * x + (y & 1);
			const SDL_Rect r = {rect.x + int((c - w + 1) * 17 * sx), rect.y + int((y - w - h + 1) * 11 * sy),
				std::max(2, int((w + h) * 17 * sx)), std::max(2, int((w + h) * 11 * sy))};
			SDL_RenderFillRect(renderer_, &r);
		}
	}
	const SDL_Rect frame = {rect.x + int(camera.x * sx), rect.y + int(camera.y * sy), std::max(3, int(camera.w * sx)),
		std::max(3, int(camera.h * sy))};
	draw_minimap_frame(renderer_, frame.x, frame.y, frame.x + frame.w - 1, frame.y + frame.h - 1);
	SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
	const int player = save.player;
	for_each_ship(g, battle, [&](size_t e) {
		if (g.get<uint8_t>(e, 0x12A) & 0x6) {
			return;
		}
		const uint32_t index = g.get<uint32_t>(e, 0x4);
		if (index >= save.ships.size()) {
			return;
		}
		const p3::data::SavedShip& ship = save.ships[index];
		SDL_Color c = {255, 255, 255, 255};
		if (ship.owner() == player) {
			c = {0, 0, 255, 255};
		} else if (ship.status() == 0x12) {
			c = {0x28, 0x28, 0x28, 255};
		} else if (ship.owner() < save.merchants.size() && save.merchants[ship.owner()].memory.u16(0x8) == 0) {
			c = {255, 0, 0, 255};  // Another human's (0x5303C0 [+0x8] 0), as the town view.
		}
		const int x = rect.x + int(g.get<int16_t>(e, 0xA) * sx);
		const int y = rect.y + int(screen_y(g.get<int16_t>(e, 0xE)) * sy);
		const SDL_Rect dot = {x - 1, y - 1, 3, 3};
		SDL_SetRenderDrawColor(renderer_, c.r, c.g, c.b, 255);
		SDL_RenderFillRect(renderer_, &dot);
	});
}

const p3::data::TileDef* BattleView::pick_reef(const std::vector<const p3::data::TileDef*>& list, int w, int h,
	int x, int y) {
	std::vector<const p3::data::TileDef*> fit;
	for (const p3::data::TileDef* t : list) {
		if (t->cols == w && t->rows == h) {
			fit.push_back(t);
		}
	}
	return fit.empty() ? nullptr : fit[size_t(uint32_t(x * y) % fit.size())];
}

void BattleView::update_sea(const SaveGame& save, size_t battle) {
	if (at_town(save, battle)) {
		return;
	}
	const int details = p3::data::game_options().details;
	int snow = !save.towns.empty() ? int(save.towns[0].memory.u8(0x9BC)) : 0;
	if (p3::data::game_options().weather < 1) {
		snow = 0;
	}
	if (battle == sea_battle_ && (details >= 1) == (sea_details_ >= 1) && snow == sea_snow_) {
		return;
	}
	sea_snow_ = snow;
	sea_details_ = details;
	make_sea(save, battle);
}

void BattleView::make_sea(const SaveGame& save, size_t battle) {
	sea_battle_ = battle;
	// The picture (0x58F2E9): 201 + the world tick % SeaBattleShaderCnt, only with DETAILS 1..3 ([view+0xC328]).
	int count = 5;
	std::vector<uint8_t> iso;
	if (const CprEntry* entry = archive_.find("scripts/iso.ini"); entry && archive_.read(*entry, iso)) {
		count = p3::data::ini_int(std::string_view(reinterpret_cast<const char*>(iso.data()), iso.size()),
			"LIGHTNINGVIEW0", "SeaBattleShaderCnt", 5);
	}
	const int number = sea_details_ >= 1 && count > 0
		? 0xC9 + int(save.globals.u32(p3::data::global::kWorldTick) % uint32_t(count)) : -1;
	if (number != sea_picture_number_) {
		sea_picture_number_ = number;
		sea_picture_ = p3::data::Image();
		if (sea_picture_texture_) {
			SDL_DestroyTexture(sea_picture_texture_);
			sea_picture_texture_ = nullptr;
		}
		std::vector<uint8_t> data;
		const CprEntry* entry = number >= 0 ? archive_.find("iso/towns/" + std::to_string(number) + ".aim") : nullptr;
		if (entry && archive_.read(*entry, data) && p3::data::decode_aim(data.data(), data.size(), sea_picture_)) {
			const std::vector<uint8_t> mul = picture_mul_source(sea_picture_);
			sea_picture_texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
				sea_picture_.width, sea_picture_.height);
			if (sea_picture_texture_) {
				SDL_UpdateTexture(sea_picture_texture_, nullptr, mul.data(), sea_picture_.width * 4);
				SDL_SetTextureBlendMode(sea_picture_texture_, SDL_BLENDMODE_MUL);
				SDL_SetTextureScaleMode(sea_picture_texture_, SDL_ScaleModeLinear);
			}
		} else {
			sea_picture_ = p3::data::Image();
		}
	}
	// The map (0x589ED0 → 0x589DE0): the area's size in cells, every cell water (0x5928A0's tile of the type 0xE),
	// then the reefs and sand banks (0x610379).
	p3::data::TownMap map;
	const BattleGraph& area = save.battles;
	map.width = int(std::ceil(double(area.get<uint32_t>(battle, 0xA7C)) / p3::data::kTileWidth));
	map.height = int(std::ceil(2.0 * area.get<uint32_t>(battle, 0xA80) / (p3::data::kRowStep * 2)));
	sea_cols_ = map.width;
	sea_rows_ = map.height;
	uint16_t water = 0;
	for (const auto& [id, tile] : tile_ids_) {
		if (tile->type == 0xE) {
			water = id;
			break;
		}
	}
	const size_t cells = size_t(map.width) * size_t(map.height);
	map.ground.assign(cells, p3::data::TownCell{water, 0});
	map.objects.assign(cells, p3::data::TownCell());
	auto place = [&](const p3::data::TileDef* tile, int x, int y, std::vector<p3::data::TownCell>& layer) {
		if (!tile) {
			return;
		}
		p3::data::for_footprint(x, y, tile->cols, tile->rows, [&](const p3::data::FootprintCell& c) {
			if (c.x >= 0 && c.y >= 0 && c.x < map.width && c.y < map.height) {
				layer[size_t(c.y) * size_t(map.width) + size_t(c.x)] = {tile->id, c.slice};
			}
		});
	};
	const BattleGraph& g = save.battles;
	for (int k = 0; k < 0x40; ++k) {
		for (const size_t base : {size_t(0x872), size_t(0x672)}) {
			const int x = g.get<int16_t>(battle, base + 8 * size_t(k));
			if (x < 0) {
				continue;
			}
			const int y = g.get<int16_t>(battle, base + 8 * size_t(k) + 2);
			const int w = g.get<int16_t>(battle, base + 8 * size_t(k) + 4);
			const int h = g.get<int16_t>(battle, base + 8 * size_t(k) + 6);
			if (base == 0x872) {
				// 0x5944E0: the rock in the objects' layer, its foot (the tile's [+0x40]) in the ground's.
				const p3::data::TileDef* rock = pick_reef(rock_tiles_, w, h, x, y);
				place(rock, x, y, map.objects);
				if (rock && rock->params.size() > 1) {
					const auto foot = tile_ids_.find(uint16_t(rock->params[1]));
					place(foot != tile_ids_.end() ? foot->second : nullptr, x, y, map.ground);
				}
			} else {
				place(pick_reef(islet_tiles_, w, h, x, y), x, y, map.ground);  // (0x594640.)
			}
		}
	}
	// Its minimap (0x59CEB0), shrunk to the window (0x59D059).
	const int width = 2 * map.width + 1;
	std::vector<uint32_t> pixels(size_t(width) * size_t(map.height), 0xFF000000u);
	const std::vector<uint8_t> owners;
	std::array<uint32_t, 256> owner_colours;
	owner_colours.fill(0xFF39342Du);
	MinimapSource source;
	source.map = &map;
	source.tiles = &tiles_;
	source.owners = &owners;
	source.owner_colours = &owner_colours;
	source.town = false;
	source.picture = sea_picture_texture_ ? &sea_picture_ : nullptr;
	make_minimap_rows(source, pixels, nullptr);
	constexpr int kWindowWidth = 260, kWindowHeight = 227;  // (The minimap window's, 0x59D059: [+0x2C], [+0x30].)
	const bool shrink = width > kWindowWidth || map.height > kWindowHeight;
	const int out_w = shrink ? kWindowWidth : width;
	const int out_h = shrink ? kWindowHeight : map.height;
	if (shrink) {
		pixels = shrink_minimap(pixels, width, map.height, out_w, out_h);
	}
	if (sea_minimap_) {
		SDL_DestroyTexture(sea_minimap_);
	}
	sea_minimap_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, out_w, out_h);
	if (sea_minimap_) {
		SDL_UpdateTexture(sea_minimap_, nullptr, pixels.data(), out_w * 4);
	}
}

// 0x591335 in a battle at sea's view: its picture stretched over the area's map (the box 34 · cols + 17 by 11 · rows
// + 11 from the map's origin), the source pixels in view only.
void BattleView::draw_sea_picture(int camera_x, int camera_y, int top, int view_width, int view_height) const {
	if (!sea_picture_texture_ || sea_picture_.width <= 0 || sea_picture_.height <= 0 || sea_cols_ <= 0) {
		return;
	}
	const int cols = sea_cols_;
	const int rows = sea_rows_;
	const double sx = double(p3::data::kTileWidth * cols + p3::data::kTileWidth / 2) / sea_picture_.width;
	const double sy = double(p3::data::kRowStep * rows + p3::data::kRowStep) / sea_picture_.height;
	const int x0 = std::clamp(int(std::floor(camera_x / sx)) - 1, 0, sea_picture_.width);
	const int x1 = std::clamp(int(std::ceil((camera_x + view_width) / sx)) + 1, 0, sea_picture_.width);
	const int y0 = std::clamp(int(std::floor(camera_y / sy)) - 1, 0, sea_picture_.height);
	const int y1 = std::clamp(int(std::ceil((camera_y + view_height) / sy)) + 1, 0, sea_picture_.height);
	if (x1 <= x0 || y1 <= y0) {
		return;
	}
	const SDL_Rect src = {x0, y0, x1 - x0, y1 - y0};
	const SDL_FRect dst = {float(x0 * sx - camera_x), float(top + y0 * sy - camera_y), float((x1 - x0) * sx),
		float((y1 - y0) * sy)};
	SDL_RenderCopyF(renderer_, sea_picture_texture_, &src, &dst);
}

void BattleView::draw_minimap_frame(SDL_Renderer* renderer, int x0, int y0, int x1, int y1) {
	SDL_BlendMode before = SDL_BLENDMODE_BLEND;
	SDL_GetRenderDrawBlendMode(renderer, &before);
	SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
	SDL_SetRenderDrawColor(renderer, 99, 99, 99, 255);
	SDL_RenderDrawLine(renderer, x0, y0, x1, y0);
	SDL_RenderDrawLine(renderer, x1, y0, x1, y1);
	SDL_RenderDrawLine(renderer, x1, y1, x0, y1);
	SDL_RenderDrawLine(renderer, x0, y1, x0, y0);
	SDL_SetRenderDrawBlendMode(renderer, before);
}

bool BattleView::minimap_point(const SaveGame& save, size_t battle, const SDL_Rect& rect, int x, int y, SDL_Point& at) {
	if (x < rect.x || y < rect.y || x >= rect.x + rect.w || y >= rect.y + rect.h) {
		return false;
	}
	at = {int(double(x - rect.x) * width(save, battle) / rect.w), int(double(y - rect.y) * height(save, battle) / rect.h)};
	return true;
}

// @fn 0x610D69: a town battle's method +0x28 is 1 (0x602980), and then «Leave», «Flee» and «Plunder» are left out
// (no fleeing a town nor leaving its battle).
uint16_t BattleView::panel_buttons(const SaveGame& save, size_t battle, int player) {
	const BattleGraph& g = save.battles;
	const size_t b = battle;
	const bool town = at_town(save, battle);
	auto side_merchant = [&](size_t e) { return g.get<uint16_t>(b, 0x35A + 2 * size_t(g.get<uint8_t>(e, 0x13D))); };
	const int sel = g.ptr(b, 0x66C);
	const size_t chosen = sel >= 0 ? g.get<uint16_t>(b, 0xAD0) : 0;
	auto chosen_entry = [&](size_t i) { return g.ptr(size_t(sel), 4 * i); };
	if (chosen > 0 && (chosen_entry(0) < 0 || side_merchant(size_t(chosen_entry(0))) != uint16_t(player))) {
		return 0;
	}
	uint32_t bits = town ? 0 : 0x8000;
	// «Leave»: every ship not his out, fled or sunk (0x27) and none grappling.
	const int list = g.ptr(b, 0x4);
	const size_t ships = size_t(g.get<uint16_t>(b, 0x65A)) + g.get<uint16_t>(b, 0x658);
	for (size_t i = 0; !town && list >= 0 && i < ships; ++i) {
		const int e = g.ptr(size_t(list), 4 * i);
		if (e < 0 || side_merchant(size_t(e)) == uint16_t(player)) {
			continue;
		}
		const uint8_t f = g.get<uint8_t>(size_t(e), 0x12A);
		if ((f & 0x8) || !(f & 0x27)) {
			bits &= 0x7FFF;
		}
	}
	if (chosen == 0) {
		return uint16_t(bits);
	}
	bits |= 0x3022;
	const size_t first = size_t(chosen_entry(0));
	const uint8_t side = g.get<uint8_t>(first, 0x13D);
	const uint8_t team = g.get<uint8_t>(b, 0x559 + side);
	// «Flee», as the key (0x60F309): his team isn't 0, [+0xACB] at most 3, and an enemy of the list [+0x10]
	// without 0x66 (out, sinking, fled, ...).
	if (!town && team != 0 && g.get<uint8_t>(b, 0xACB) <= 3) {
		uint16_t k = g.get<uint16_t>(b, 0x10);
		const int next = g.ptr(b, 0xC);
		while (k != 0xFFFF && list >= 0) {
			const int e = g.ptr(size_t(list), 4 * size_t(k));
			if (e >= 0 && !(g.get<uint8_t>(size_t(e), 0x12A) & 0x66)) {
				bits |= 0x1;
				break;
			}
			k = next >= 0 ? g.get<uint16_t>(size_t(next), 2 * size_t(k)) : 0xFFFF;
		}
	}
	// «Plunder» and its pair: a side of his whose team is in [+0xAD2].
	for (size_t i = 0; !town && i < g.get<uint8_t>(b, 0x558); ++i) {
		if (g.get<uint16_t>(b, 0x35A + 2 * i) == uint16_t(player) &&
			((1u << g.get<uint8_t>(b, 0x559 + i)) & g.get<uint8_t>(b, 0xAD2))) {
			bits |= 0x300;
		}
	}
	// «Capture»: the other team has ships.
	if ((team != 0 ? g.get<uint16_t>(b, 0x658) : g.get<uint16_t>(b, 0x65A)) != 0) {
		bits |= 0x10;
	}
	for (size_t i = 0; i < chosen; ++i) {
		const int e = chosen_entry(i);
		if (e < 0) {
			continue;
		}
		const uint8_t f = g.get<uint8_t>(size_t(e), 0x12A);
		bits = (f & 0x20) ? bits | 0x4 : bits & ~0x2u;
		bits = (f & 0x1) ? bits | 0x4000 : bits & ~0x2000u;
		if (g.get<uint8_t>(size_t(e), 0x13E) != 0) {
			bits = (f & 0x80) ? (bits & ~0x200u) | 0x40 : (bits & ~0x20u) | 0x400;
		} else {
			bits &= ~0x220u;
		}
	}
	if (bits & 0x2) {
		return 0x2;
	}
	if (bits & 0x20) {
		bits &= ~0x40u;
	}
	if (bits & 0x200) {
		bits &= ~0x400u;
	}
	if (bits & 0x2000) {
		bits &= ~0x4000u;
	}
	return uint16_t(bits);
}

int BattleView::ship_at(int x, int y, bool& own) const {
	constexpr int kFinger = 12;  // Around the picture, for the finger.
	int best = -1;
	long nearest = 0;
	for (const Hit& h : hits_) {
		if (x < h.rect.x - kFinger || x >= h.rect.x + h.rect.w + kFinger || y < h.rect.y - kFinger ||
			y >= h.rect.y + h.rect.h + kFinger) {
			continue;
		}
		const long d = long(x - h.anchor.x) * (x - h.anchor.x) + long(y - h.anchor.y) * (y - h.anchor.y);
		if (best < 0 || d < nearest) {
			best = h.place;
			nearest = d;
			own = h.own;
		}
	}
	return best;
}

int BattleView::tower_at(const SaveGame& save, size_t battle, int x, int y) {
	if (!at_town(save, battle)) {
		return -1;
	}
	const BattleGraph& g = save.battles;
	int best = -1;
	long nearest = 0;
	for (size_t k = 0; k < 4; ++k) {
		const int tx = g.get<uint16_t>(battle, 0x1E9E + 2 * k);
		if (tx == 0xFFFF || g.get<int32_t>(battle, 0x1EC4 + 4 * k) == 0) {
			continue;
		}
		const int ty = screen_y(g.get<uint16_t>(battle, 0x1EA6 + 2 * k));
		// Its picture about its place (the place is 2 rows above its cell, on its body): 40 each side, 70 above
		// and its cell below, a finger's width more.
		if (x < tx - 40 || x > tx + 40 || y < ty - 70 || y > ty + 2 * p3::data::kRowStep + p3::data::kTileHeight) {
			continue;
		}
		const long d = long(x - tx) * (x - tx) + long(y - ty) * (y - ty);
		if (best < 0 || d < nearest) {
			best = int(k);
			nearest = d;
		}
	}
	return best;
}

void BattleView::mark_order(int x, int y, uint32_t now) {
	order_mark_ = {x, y};
	order_time_ = now;
	order_marked_ = true;
}

std::vector<uint16_t> BattleView::player_ships(const SaveGame& save, size_t battle, int player) {
	const BattleGraph& g = save.battles;
	std::vector<uint16_t> out;
	for_each_ship(g, battle, [&](size_t e) {
		const uint8_t side = g.get<uint8_t>(e, 0x13D);
		if (g.get<uint16_t>(battle, 0x35A + 2 * size_t(side)) == uint16_t(player) && !(g.get<uint8_t>(e, 0x12A) & 0x6)) {
			out.push_back(g.get<uint16_t>(e, 0x138));
		}
	});
	return out;
}

bool BattleView::ship_point(const SaveGame& save, size_t battle, uint16_t place, SDL_Point& point) {
	const BattleGraph& g = save.battles;
	bool found = false;
	for_each_ship(g, battle, [&](size_t e) {
		if (!found && g.get<uint16_t>(e, 0x138) == place) {
			point = {g.get<int16_t>(e, 0xA), screen_y(g.get<int16_t>(e, 0xE))};
			found = true;
		}
	});
	return found;
}

int BattleView::scene_entry(const SaveGame& save, size_t battle, uint16_t place) {
	const BattleGraph& g = save.battles;
	int found = -1;
	for_each_ship(g, battle, [&](size_t e) {
		if (found < 0 && g.get<uint16_t>(e, 0x138) == place) {
			found = int(e);
		}
	});
	return found;
}

uint8_t BattleView::sails_step(const SaveGame& save, size_t battle, bool up) {
	const BattleGraph& g = save.battles;
	const int sel = g.ptr(battle, 0x66C);
	const size_t n = g.get<uint16_t>(battle, 0xAD0);
	uint8_t v = up ? 0 : 4;
	for (size_t i = 0; sel >= 0 && i < n; ++i) {
		const int e = g.ptr(size_t(sel), 4 * i);
		if (e < 0) {
			continue;
		}
		const uint8_t s = g.get<uint8_t>(size_t(e), 0x148);
		v = up ? std::max(v, s) : std::min(v, s);
	}
	if (up && v < 4) {
		++v;
	} else if (!up && v > 0) {
		--v;
	}
	return v;
}

bool BattleView::player_ships_centre(const SaveGame& save, size_t battle, int player, SDL_Point& centre) {
	const BattleGraph& g = save.battles;
	int64_t sx = 0;
	int64_t sy = 0;
	int n = 0;
	for_each_ship(g, battle, [&](size_t e) {
		const uint8_t side = g.get<uint8_t>(e, 0x13D);
		const int x = g.get<int16_t>(e, 0xA);
		const int y = g.get<int16_t>(e, 0xE);
		if (g.get<uint16_t>(battle, 0x35A + 2 * size_t(side)) != uint16_t(player) || (g.get<uint8_t>(e, 0x12A) & 0x2) ||
			(x == 0 && y == 0)) {
			return;  // Not his, out, or not placed yet (the formation, 0x6079D0, comes with the first step).
		}
		sx += x;
		sy += screen_y(y);
		++n;
	});
	if (n == 0) {
		return false;
	}
	centre = {int(sx / n), int(sy / n)};
	return true;
}

void BattleView::draw(const SaveGame& save, size_t battle, int camera_x, int camera_y, int top, int view_width,
	int view_height, uint32_t now, const std::vector<uint16_t>& selection, std::vector<BattleLabel>& labels,
	const BattleTownLayer* town) {
	const BattleGraph& g = save.battles;
	hits_.clear();
	missing_looks_ = false;
	const SDL_Rect clip = {0, top, view_width, view_height};
	SDL_RenderSetClipRect(renderer_, &clip);

	// The ripples, with P2.CFG's DETAILS from 2: the game's (the map the screen's size, the view's move its scroll;
	// some under way, the water drawn into a texture to be bent), or with the options' «Water ripples: simple» the
	// viewer's by eye (further down).
	const bool ripples = p3::data::game_options().details >= 2;
	const bool simple = p3::data::game_options().simple_ripples;
	const bool game_ripples = ripples && !simple;
	if (simple != ripple_simple_) {
		ripple_simple_ = simple;
		game_ripples_.clear();
		ripples_.reset();
	}
	int screen_w = 0;
	int screen_h = 0;
	SDL_GetRendererOutputSize(renderer_, &screen_w, &screen_h);
	screen_w &= ~7;
	screen_h &= ~7;
	const RippleView rv = {camera_x, camera_y, top, view_width, screen_h};
	bool bend = false;
	if (game_ripples && screen_w > 0 && screen_h > 0) {
		game_ripples_.resize(screen_w, screen_h);
		game_ripples_.scroll(camera_x - ripple_camera_.x, camera_y - ripple_camera_.y);
		if (game_ripples_.active()) {
			if (!bend_) {
				bend_ = std::make_unique<RippleBend>(renderer_);
			}
			bend = bend_->begin(screen_w, screen_h);
		}
	}
	ripple_camera_ = {camera_x, camera_y};

	// The water.
	if (SDL_Texture* water = water_[(now / kWaterFrameMs) % 9]) {
		const int x0 = -(((camera_x % kWaterWidth) + kWaterWidth) % kWaterWidth);
		const int y0 = top - (((camera_y % kWaterHeight) + kWaterHeight) % kWaterHeight);
		for (int y = y0; y < top + view_height; y += kWaterHeight) {
			for (int x = x0; x < view_width; x += kWaterWidth) {
				const SDL_Rect dst = {x, y, kWaterWidth, kWaterHeight};
				SDL_RenderCopy(renderer_, water, nullptr, &dst);
			}
		}
	}

	if (town) {
		// The town's battle map over the water: its ground, then (below) its buildings among the ships.
		if (town->ground) {
			town->ground(camera_x, camera_y - top);
		}
	} else {
		draw_reefs(save, battle, camera_x, camera_y, top, view_width, view_height);
	}
	// The town's objects (its buildings, trees...) up to a row of its cells: those behind a ship before it.
	auto town_rows = [&](int last_row) {
		if (town && town->objects) {
			town->objects(camera_x, camera_y - top, last_row);
		}
	};

	// The ships, back to front: each one's shadow, then its picture; a sinking one's two parts.
	struct Drawn {
		int x;  // On the screen.
		int y;
		float ax;  // In the area's screen pixels.
		float ay;
		size_t entry;
		const Anim* look;
		int frame;
		const Sinking* sinking;
	};
	std::vector<Drawn> ships;
	const int player = save.player;
	std::map<size_t, bool> present;
	for_each_ship(g, battle, [&](size_t e) {
		const uint8_t flags = g.get<uint8_t>(e, 0x12A);
		if ((flags & 0x2) && !(flags & 0x4)) {
			return;  // Out of the battle (0x620AED: its sprite removed).
		}
		const uint32_t index = g.get<uint32_t>(e, 0x4);
		if (index >= save.ships.size()) {
			return;
		}
		present[e] = true;
		const p3::data::SavedShip& ship = save.ships[index];
		const uint8_t dir = g.get<uint8_t>(e, 0x11);
		const float ax = float(g.get<int16_t>(e, 0xA));
		const float ay = float(screen_y(g.get<int16_t>(e, 0xE)));
		const Sinking* sinking = nullptr;
		if (flags & 0x4) {
			// 0x6201A2: it sinks once its course is near one of 8 ((d − 16) & 0x18 none); the viewer doesn't
			// wait more than 3 s for it.
			Sinking& s = sinking_[e];
			if (!s.started) {
				if (s.start == 0) {
					s.start = now | 1;
				}
				if (((dir - 16) & 0x18) == 0 || now - s.start > 3000) {
					const int dir8 = ((dir + 16) >> 5) & 7;
					s.started = true;
					s.start = now;
					s.upper = sinking_path(ship.type() & 3, true, dir8);
					s.lower = sinking_path(ship.type() & 3, false, dir8);
					for (const char* flotsam : kFlotsam) {
						want(flotsam);  // (Its wreck's pieces, at the upper part's frame 12.)
					}
					want(s.upper);
					want(s.lower);
				}
			}
			if (s.started) {
				sinking = &s;
			}
		} else if (3 * int64_t(ship.health()) <= 2 * int64_t(ship.max_health()) && ship.max_health() > 0) {
			// 0x620CDE: a ship at two thirds of its hull or less smokes, a puff each 1200 · hull / max + 200 ms, in
			// the grey 25 + 345 · hull / max (0x620D5F..0x620D96: the more damaged the darker).
			uint32_t& next = burning_[e];
			if (int32_t(now - next) >= 0) {
				smoke(save, battle, ax, ay, now,
					uint8_t(345 * uint32_t(std::max(ship.health(), 0)) / uint32_t(ship.max_health()) + 0x19));
				next = now + uint32_t(1200 * int64_t(std::max(ship.health(), 0)) / ship.max_health()) + 200;
			}
		}
		if (!sinking && !(flags & 0x4) && ripples && simple) {
			// (By eye: a ship that moves drops a ripple by its bow each frame, to one side and then the other, farther
			// out the faster it goes. The game's 0x56DA6F is a docked ship's bob's, TownView::bob_port_figures; its
			// ships' ripples come from their figures' moves, 0x58C1B0.)
			const auto last = last_place_.find(e);
			if (last != last_place_.end()) {
				const float moved = std::hypot(ax - last->second.x, ay - last->second.y);
				if (moved > 0.05f) {
					const float fx = sine256(dir), fy = -sine256(dir + 0x40) * 11.0f / 17.0f;
					const float side = (bow_side_ ? 1.0f : -1.0f) * (5.0f + std::min(moved * 6.0f, 8.0f));
					ripples_.drop(int(ax + fx * 22.0f - fy * side), int(ay + fy * 22.0f + fx * side),
						SimpleRipples::kBowDrop);
				}
			}
			last_place_[e] = {ax, ay};
		}
		const int sails = std::min<int>(g.get<uint8_t>(e, 0x26), 4);
		const Anim* look = ship_look(ship.type() & 3, hull_state(ship), sails);
		if (!look && !sinking) {
			missing_looks_ = true;
		}
		const int frames = look ? int(look->lcr.directions.size()) : 32;
		const int frame = ((dir * frames + 128) >> 8) & (frames - 1);
		ships.push_back({int(ax) - camera_x, top + int(ay) - camera_y, ax, ay, e, look, frame, sinking});
	});
	for (auto it = sinking_.begin(); it != sinking_.end();) {
		it = present.count(it->first) ? std::next(it) : sinking_.erase(it);
	}
	for (auto it = sink_frame_.begin(); it != sink_frame_.end();) {
		it = present.count(it->first) ? std::next(it) : sink_frame_.erase(it);
	}
	std::sort(ships.begin(), ships.end(), [](const Drawn& a, const Drawn& b) { return a.y < b.y; });
	bow_side_ = !bow_side_;
	for (auto it = last_place_.begin(); it != last_place_.end();) {
		it = present.count(it->first) ? std::next(it) : last_place_.erase(it);
	}
	if (game_ripples) {
		// 0x58C108..0x58C337 in a battle ([view+0xC324] past the towns): a step each 40 ms, at most 5 a frame; before
		// each, each ship's figure's ripple point moved toward its place (x, y · 22 / 34) by the distance over the
		// steps left (16.16) and, if it moved, a drop there (and with the game faster than 200 ms a tick one more a
		// pixel to its right).
		std::map<size_t, std::array<int32_t, 2>> points;
		for (const Drawn& d : ships) {
			if (d.sinking || (g.get<uint8_t>(d.entry, 0x12A) & 0x4)) {
				continue;
			}
			const std::array<int32_t, 2> at = {int32_t(g.get<int16_t>(d.entry, 0xA)),
				int32_t(g.get<int16_t>(d.entry, 0xE)) * 22 / 34};
			const auto known = ripple_points_.find(d.entry);
			points[d.entry] = known != ripple_points_.end() ? known->second : at;  // (0x56C8A5: its place as it starts.)
		}
		ripple_points_.swap(points);
		constexpr uint32_t kInterval = 40;
		if (ripple_last_ == 0) {
			ripple_last_ = now;  // (The game's [view+0xC170] from its start; here the battle's first frame.)
		}
		if (now > ripple_last_ + kInterval) {
			uint32_t due = ((now - ripple_last_) << 16) / kInterval;
			const int whole = int32_t(due) >> 16;
			ripple_last_ += kInterval * uint32_t(whole);
			for (int steps = std::min(whole, 5); steps > 0; --steps, due -= 0x10000) {
				for (auto& [e, p] : ripple_points_) {
					const int32_t dx = int32_t(g.get<int16_t>(e, 0xA)) - p[0];
					const int32_t dy = int32_t(g.get<int16_t>(e, 0xE)) * 22 / 34 - p[1];
					if (dx == 0 && dy == 0) {
						continue;
					}
					const int32_t ix = int32_t(uint32_t(dx) << 16) / int32_t(due);
					const int32_t iy = int32_t(uint32_t(dy) << 16) / int32_t(due);
					if (ix == 0 && iy == 0) {
						continue;
					}
					p[0] += ix;
					p[1] += iy;
					game_drop(uint16_t(p[0]), uint16_t(p[1]), rv);
					if (ms_per_tick_ < 200) {
						game_drop(uint16_t(p[0] + 1), uint16_t(p[1]), rv);
					}
				}
				game_ripples_.step();
			}
		}
		// Then the effects' drops since the last frame (the creatures' step after the tick).
		for (const std::array<int, 2>& at : ripple_drops_) {
			game_drop(uint16_t(at[0]), uint16_t(at[1]), rv);
		}
	} else {
		ripple_points_.clear();
	}
	ripple_drops_.clear();
	if (ripples && simple) {
		ripples_.step(camera_x, camera_y, view_width, view_height, now,
			town ? town->water : std::function<bool(int, int)>());
		ripples_.draw(camera_x, camera_y, top);
	}
	for (const Drawn& d : ships) {
		if (d.sinking) {
			if (const Anim* upper = anim(d.sinking->upper)) {
				const uint32_t fps = std::max<uint32_t>(upper->lcr.fps, 1);
				const size_t n = upper->lcr.directions[0].size();
				const size_t frame = size_t((now - d.sinking->start) * fps / 1000);
				if (frame < n) {
					draw_frame(*upper, 0, int(frame), d.x, d.y, 255, true);
				}
			}
		} else if (d.look) {
			draw_frame(*d.look, d.frame, 0, d.x, d.y, 255, true);
		}
	}
	if (game_ripples) {
		// Each ship's figure's picture into the water (0x56B8C0, 0x5889CB..), then the bend (0x5889D9..0x588A31).
		for (const Drawn& d : ships) {
			if (!d.sinking && d.look && !(g.get<uint8_t>(d.entry, 0x12A) & 0x4)) {
				draw_frame(*d.look, d.frame, 0, d.x, d.y, 255, false);
			}
		}
		if (bend) {
			bend_->end(game_ripples_, water_colour_, 0, top, view_width, top + view_height);
		}
	}
	// The effects, each once: those of the water's list (a wreck's pieces) here, after the bend and before the ships
	// (0x588A36: 0x59A320); the others (the guns' smoke and fire, the splashes, the hits, the smoke) after them.
	auto draw_effects = [&](bool water) {
		for (auto it = effects_.begin(); it != effects_.end();) {
			if (it->water != water) {
				++it;
				continue;
			}
			const Anim* a = anim(it->anim);
			const auto known = anims_.find(it->anim);
			const uint32_t age = now - it->start;
			if (known != anims_.end() && !a) {
				it = effects_.erase(it);  // Its animation didn't load.
				continue;
			}
			if (a) {
				const uint32_t fps = std::max<uint32_t>(a->lcr.fps, 1);
				const size_t frame = size_t(uint64_t(age) * fps / 1000);
				const std::vector<LcrFrame>& frames = a->lcr.directions[size_t(it->dir) % a->lcr.directions.size()];
				if (frame >= frames.size()) {
					it = effects_.erase(it);
					continue;
				}
				const int x = int(it->x + it->vx * float(age) / 1000.0f) - camera_x;
				const int y = top + int(it->y + it->vy * float(age) / 1000.0f) - camera_y;
				draw_frame(*a, it->dir, int(frame), x, y, it->alpha, false, it->grey);
			} else if (age > 5000) {
				it = effects_.erase(it);  // Never loaded in time.
				continue;
			}
			++it;
		}
	};
	draw_effects(true);
	// A sinking ship's lower part (0x12/0x40..0x43: the number's 0x40, the water's list, under every ship), once at its
	// frames per second, at the alpha its [+0x30] gets when it is made (0x6201E7, 0x620255, 0x620317: 0x80, a holk's
	// 0xFF; 0x579D85 draws an effect but the smoke at that alpha); without the view's animations (DETAILS 0) not drawn
	// at all: the effect's draw @fn 0x579B80,
	// its placing 0x57A150 (no water list, no ripple drops), its look's change 0x57A4A0, its going 0x57A650, its step
	// @fn 0x57A8C0 (at 0x57AC70: its frame and place kept, no dirty rectangles) and 0x57B110 (at 0x57B142) all skip the
	// numbers 0x40..0x43 when [view+0xC594] is 0: the part lives its time unseen.
	if (p3::data::game_options().details >= 1) {
		for (const Drawn& d : ships) {
			if (!d.sinking) {
				continue;
			}
			const Sinking& s = sinking_[d.entry];
			if (const Anim* a = anim(s.lower)) {
				const uint32_t fps = std::max<uint32_t>(a->lcr.fps, 1);
				const size_t frame = size_t((now - s.start) * fps / 1000);
				const uint32_t index = save.battles.get<uint32_t>(d.entry, 0x4);
				const bool holk = index < save.ships.size() && (save.ships[index].type() & 3) == 3;
				if (frame < a->lcr.directions[0].size()) {
					draw_frame(*a, 0, int(frame), d.x, d.y, holk ? 0xFF : 0x80, false);
				}
			}
		}
	}
	for (const Drawn& d : ships) {
		const uint32_t index = g.get<uint32_t>(d.entry, 0x4);
		const p3::data::SavedShip& ship = save.ships[index];
		// The town's rows whose cells are wholly behind the ship's place (a cell's diamond is 21 high, rows 11
		// apart).
		town_rows((int(d.ay) - p3::data::kTileHeight) / p3::data::kRowStep);
		if (d.sinking) {
			// Its upper part (the lower one in the water's list, above) once at its frames per second; while its first
			// 10 frames play, two puffs of smoke (0x620944; a frame of the viewer each 50 ms at most).
			Sinking& s = sinking_[d.entry];
			for (const std::string* part : {&s.upper}) {
				const Anim* a = anim(*part);
				if (!a) {
					continue;
				}
				const uint32_t fps = std::max<uint32_t>(a->lcr.fps, 1);
				const size_t frame = size_t((now - s.start) * fps / 1000);
				// 0x6203D1: each new frame of the upper part (its last kept, [+0x154]) drops the game's ripples
				// (game_sink_drops); the simple ones by eye up to 0xC: its middle first, then circles of 32 points,
				// wider each frame.
				auto drop_frame = sink_frame_.find(d.entry);
				if (part == &s.upper && frame <= 0xC &&
					(drop_frame == sink_frame_.end() || drop_frame->second != int(frame))) {
					sink_frame_[d.entry] = int(frame);
					if (frame == 0xC) {
						// 0x620883: 2 · its type + 4 pieces of its wreck (0x12/0xC0), each at rand() % 128 - 64 from
						// it (its y first, then · 11 / 17; then its x), the look one of the four at random.
						const int16_t sx = g.get<int16_t>(d.entry, 0xA);
						const int32_t sy = g.get<int16_t>(d.entry, 0xE);
						const int count = 2 * int(save.ships[index].memory.u8(0xE)) + 4;
						for (int k = 0; k < count && effects_.size() < kMaxEffects; ++k) {
							const int y = (int(next_random() & 0x7F) + sy - 0x40) * 11 / 17;
							const int x = int(next_random() & 0x7F) + sx - 0x40;
							spawn(kFlotsam[next_random() % 4], 0, float(x), float(y), now);
							effects_.back().water = true;
						}
					}
					if (game_ripples) {
						game_sink_drops(g, d.entry, int(frame), rv);
					} else if (ripples && simple && frame == 0) {
						ripples_.drop(int(d.ax), int(d.ay), SimpleRipples::kSinkDrop);  // (By eye, the simple ones.)
					} else if (ripples && simple) {
						const float r = 4.0f + 4.0f * float(frame);
						for (int k = 0; k < 0x40; k += 2) {
							ripples_.drop(int(d.ax + r * sine256(k * 4)), int(d.ay - r * sine256(k * 4 + 0x40) * 11.0f / 17.0f),
								SimpleRipples::kSinkDrop / 2);
						}
					}
				}
				if (frame < a->lcr.directions[0].size()) {
					draw_frame(*a, 0, int(frame), d.x, d.y, 255, false);
				}
				if (part == &s.upper && frame < 10 && now - s.smoke >= 50) {
					s.smoke = now;
					smoke(save, battle, d.ax, d.ay, now, 0x19);  // (Their [+0x30] 0x19: 0x6209BB.)
					smoke(save, battle, d.ax, d.ay, now, 0x19);
				}
			}
			continue;
		}
		int top_y = d.y - 60;
		const uint8_t side = g.get<uint8_t>(d.entry, 0x13D);
		const bool own = int(g.get<uint16_t>(battle, 0x35A + 2 * size_t(side))) == player;
		const uint16_t place = g.get<uint16_t>(d.entry, 0x138);
		Hit hit;
		hit.place = place;
		hit.own = own;
		hit.anchor = {d.x, d.y};
		hit.rect = {d.x - 30, d.y - 80, 60, 100};
		int pennant_top = d.y;
		if (d.look) {
			draw_frame(*d.look, d.frame, 0, d.x, d.y, 255, false);
			// Its pennant (0x56CA0B at the look's point of that direction), turned to the wind ([+0x670]: the town
			// view's [+0x598]) and waving faster the stronger it blows (0x568EA0: a frame's time less its
			// [+0x671] / 20).
			const std::vector<SDL_Point>& offsets = pennant_offsets_[size_t(ship.type() & 3)];
			const Anim* pennant = anim(kPennant);
			if (pennant && size_t(d.frame) < offsets.size() && !(g.get<uint8_t>(d.entry, 0x12A) & 0x4)) {
				const int wind = g.get<uint8_t>(battle, 0x670);
				const int strength = std::min<int>(g.get<uint8_t>(battle, 0x671), 19);
				const int dirs = int(pennant->lcr.directions.size());
				const int dir = ((wind * dirs + 128) >> 8) & (dirs - 1);
				const uint32_t period = std::max<uint32_t>(30, (1000 / std::max<uint32_t>(pennant->lcr.fps, 1)) *
						uint32_t(20 - strength) / 20);
				const size_t n = std::max<size_t>(pennant->lcr.directions[size_t(dir)].size(), 1);
				// Each ship's own pace (its scene's block), as each game sprite keeps its own clock.
				const int frame = int((now / period + d.entry) % n);
				const int px = d.x + offsets[size_t(d.frame)].x, py = d.y + offsets[size_t(d.frame)].y;
				draw_frame(*pennant, dir, frame, px, py, 255, false);
				const std::vector<LcrFrame>& pf = pennant->lcr.directions[size_t(dir)];
				if (!pf.empty()) {
					const LcrFrame& p0 = pf[size_t(frame) % pf.size()];
					pennant_top = py - (p0.anchor_y - p0.body.y);  // The label goes over it, not on it.
				}
			}
			const LcrFrame& f = d.look->lcr.directions[size_t(d.frame)][0];
			const int body_top = d.y - (f.anchor_y - f.body.y);
			top_y = std::min(body_top, pennant_top);
			hit.rect = {d.x - (f.anchor_x - f.body.x), body_top, f.body.w, f.body.h};
		}
		if (g.get<uint8_t>(d.entry, 0x12A) & 0x4) {
			continue;  // Sinking: no label, no touch.
		}
		hits_.push_back(hit);
		BattleLabel label;
		label.x = d.x;
		label.y = top_y - 2;
		label.name = ship.name();
		label.sailors = ship.sailors();
		label.hull = ship.max_health() > 0 ? int(int64_t(ship.health()) * 100 / ship.max_health()) : 0;
		label.firepower = ship.memory.s32(0x120);
		label.own = own;
		label.selected = own && std::find(selection.begin(), selection.end(), place) != selection.end();
		labels.push_back(label);
	}

	town_rows(1 << 20);  // The rest of the town.
	if (town) {
		draw_towers(save, battle, camera_x, camera_y, top, now);
	}

	// (Their lines' drawing under it, @skip 0x585A90, @skip 0x585BD0, @skip 0x585DC0: SDL's here.)
	// The order lines (@fn 0x56DD20, from method +0x20 while [+0xAE0] isn't −1): from where each chosen ship of
	// the player was when the order to go went ([+0xAE0 + 8 · i], [+0xAE4 + 8 · i], y · 22 / 34) to its point
	// ([+0x12D8], [+0x12DC]); the game clears them after a frame once the order is let go ([+0x12E0] 0: the
	// viewer, clear_order_lines). Each figure keeps its line at its alpha 60 ([+0x90]) while the order is held; the
	// call of the frame it's let go (its last argument, [+0x98], 1) has it fade from 60 by 10 · (the 40 ms periods
	// passed + 1) each 40 ms (@fn 0x56D060's 0x56DA91..0x56DB06; drawn white at that alpha by @fn 0x56DD70: here in
	// the viewer's colour, its alpha 160 at 60). And the marker of the last order (mark_order).
	const int sel = g.ptr(battle, 0x66C);
	if (g.get<int32_t>(battle, 0xAE0) != -1 && sel >= 0) {
		order_lines_.clear();
		const int tx = int(g.get<uint32_t>(battle, 0x12D8));
		const int ty = g.get<int32_t>(battle, 0x12DC);
		for (uint16_t i = 0; i < g.get<uint16_t>(battle, 0xAD0) && i < 0xF0; ++i) {
			const int32_t fx = g.get<int32_t>(battle, 0xAE0 + 8 * size_t(i));
			if (fx != -1) {
				order_lines_.push_back({fx, g.get<int32_t>(battle, 0xAE4 + 8 * size_t(i)), tx, ty});
			}
		}
		line_alpha_ = 60;
		line_due_ = now + 40;
		line_fading_ = g.get<uint8_t>(battle, 0x12E0) == 0;
	} else if (line_fading_ && line_alpha_ > 0 && now > line_due_) {
		line_alpha_ = std::max(0, line_alpha_ - 10 * (int((now - line_due_) / 40) + 1));
		line_due_ += 40;
		if (line_due_ <= now) {
			line_due_ = now + 40;
		}
	}
	if (line_alpha_ > 0) {
		SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(renderer_, 255, 245, 200, Uint8(160 * line_alpha_ / 60));
		for (const OrderLine& l : order_lines_) {
			const int x0 = l.x0 - camera_x;
			const int y0 = top + l.y0 - camera_y;
			const int x1 = l.x1 - camera_x;
			const int y1 = top + l.y1 - camera_y;
			const int steps = std::max(1, int(std::hypot(double(x1 - x0), double(y1 - y0)) / 12));
			for (int k = 0; k < steps; k += 2) {  // Dashes of 12 pixels.
				SDL_RenderDrawLine(renderer_, x0 + (x1 - x0) * k / steps, y0 + (y1 - y0) * k / steps,
					x0 + (x1 - x0) * (k + 1) / steps, y0 + (y1 - y0) * (k + 1) / steps);
			}
		}
	}
	if (order_marked_ && now - order_time_ < 900) {
		const Uint8 a = Uint8(255 - (now - order_time_) * 255 / 900);
		const int x = order_mark_.x - camera_x;
		const int y = top + order_mark_.y - camera_y;
		const int r = 6 + int(now - order_time_) / 60;
		SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(renderer_, 255, 245, 200, a);
		for (int k = 0; k < 24; ++k) {  // A ring that widens and fades, flattened as the water.
			const double t0 = k * 6.2831853 / 24, t1 = (k + 1) * 6.2831853 / 24;
			SDL_RenderDrawLine(renderer_, x + int(r * std::cos(t0)), y + int(r * 0.6 * std::sin(t0)),
				x + int(r * std::cos(t1)), y + int(r * 0.6 * std::sin(t1)));
		}
	} else {
		order_marked_ = false;
	}

	draw_effects(false);

	draw_splinters(camera_x, camera_y, top, now);

	// (The game's sprite of a ball and its cells under it, @skip 0x568840, @skip 0x559810: SDL's here.)
	// The cannon balls (@fn 0x6038C0): drawn ahead of their place by their speed, raised by their arc.
	const int list = g.ptr(battle, 0x668);
	const size_t slots = g.get<uint16_t>(battle, 0xACC);
	for (size_t k = 0; k < slots && list >= 0 && ball_; ++k) {
		const int ball = g.ptr(size_t(list), 4 * k);
		if (ball < 0) {
			continue;
		}
		const size_t bb = size_t(ball);
		const int tx = g.get<int16_t>(bb, 0x0);
		const int ty = g.get<int16_t>(bb, 0x2);
		const int bx = g.get<int16_t>(bb, 0x6);
		const int by = g.get<int16_t>(bb, 0xA);
		const int32_t flight = g.get<int32_t>(bb, 0x1C);
		if (flight <= 0) {
			continue;
		}
		const int t = g.get<int16_t>(bb, 0x32);
		const double dd = std::sqrt(double((tx - bx) * (tx - bx) + (ty - by) * (ty - by)));
		const int dist = int(dd);
		const int lead = t * 512 / flight - 0x6F;
		const int x = bx + (g.get<int32_t>(bb, 0xC) / 256) * lead / 1328;
		const int y = by + (g.get<int32_t>(bb, 0x10) / 256) * lead / 1328;
		const int frac = dist * 256 / flight;
		const int off = frac > 128 ? frac - 128 : 128 - frac;
		const int height = t - ((off * off * t) >> 14) + int(g.get<uint16_t>(bb, 0x34)) * dist / flight;
		const int sx = x - camera_x;
		const int sy = top + screen_y(y) - camera_y;
		// The game's ball (4 · 4) twice its size, as the viewer's other small pictures: on the Vita's screen it
		// was hardly seen; its shadow on the water under it.
		SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
		SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 110);
		const SDL_Rect shadow[2] = {{sx - 3, sy - 1, 7, 3}, {sx - 2, sy - 2, 5, 5}};
		SDL_RenderFillRects(renderer_, shadow, 2);
		const SDL_Rect dst = {sx - 4, sy - height - 4, 8, 8};
		SDL_RenderCopy(renderer_, ball_, nullptr, &dst);
	}

	draw_clouds(save, battle, camera_x, camera_y, top, view_width, view_height, now);

	// The marks flashing over the enemies sent against (flash_mark): @fn 0x56D060's first part (0x56D069..0x56D168,
	// each 20 ms while its [+0x3A] is past 1: 2 its alpha up by 30 till 0xA0 or more, then 3, down by 30 till 0x1E or
	// less, then 0, gone), drawn as the chosen ships' mark (the look's page 0, markerpfeil01: the arrow) in its colour at
	// that alpha, its height (the look's parameter 2) over its place (here without the town's bob, as this view's
	// chosen arrow).
	for (auto it = flashes_.begin(); it != flashes_.end();) {
		MarkFlash& f = it->second;
		if (f.state > 1 && f.due < now) {
			if (f.state == 2) {
				f.alpha = uint8_t(f.alpha + 0x1E);
				if (f.alpha >= 0xA0) {
					f.state = 3;
				}
			} else {
				f.alpha = uint8_t(f.alpha + 0xE2);
				if (f.alpha <= 0x1E) {
					f.state = 0;
				}
			}
			f.due = now + 20;
		}
		it = f.state == 0 ? flashes_.erase(it) : std::next(it);
	}
	int arrow_w = 0;
	int arrow_h = 0;
	if (arrow_ && !flashes_.empty() && SDL_QueryTexture(arrow_, nullptr, nullptr, &arrow_w, &arrow_h) == 0) {
		for (const Drawn& d : ships) {
			const auto f = flashes_.find(g.get<uint16_t>(d.entry, 0x138));
			if (f == flashes_.end() || d.sinking || !d.look || d.look->lcr.params.size() < 3) {
				continue;
			}
			const int height = int(d.look->lcr.params[2]);
			const SDL_Rect at = {d.x - arrow_w / 2, d.y - height - arrow_h, arrow_w, arrow_h};
			const uint32_t c = f->second.colour;
			SDL_SetTextureColorMod(arrow_, uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c));
			SDL_SetTextureAlphaMod(arrow_, f->second.alpha);
			SDL_RenderCopy(renderer_, arrow_, nullptr, &at);
		}
		SDL_SetTextureColorMod(arrow_, 90, 150, 255);  // (Back to the chosen ships' blue.)
		SDL_SetTextureAlphaMod(arrow_, 255);
	}
	SDL_RenderSetClipRect(renderer_, nullptr);
}

// @fn 0x6018DB (a town battle's method +0x20, before the sea's): for each standing tower ([+0x1EC4 + 4k] its
// strength, [+0x1E9E + 2k], [+0x1EA6 + 2k] its place in the area), at 391000 / 3 or less a puff of the burning
// smoke (0x12/0x24) about it each 200 + 1200 · strength / 196000 ms (the game's first wait is a wrapped number
// that its next frame brings down to that), drifting with the wind; below 196000 / 3, a fire on it (0x12/0xB0)
// of level 2 − strength · 6 / 196000: 1 small, 2 middling (a fire of another level replaces it; none at 0).
void BattleView::draw_towers(const SaveGame& save, size_t battle, int camera_x, int camera_y, int top, uint32_t now) {
	const BattleGraph& g = save.battles;
	for (size_t k = 0; k < towers_.size(); ++k) {
		TowerFire& t = towers_[k];
		const int32_t strength = g.get<int32_t>(battle, 0x1EC4 + 4 * k);
		const int x = g.get<uint16_t>(battle, 0x1E9E + 2 * k);
		const int y = g.get<uint16_t>(battle, 0x1EA6 + 2 * k);
		if (strength == 0) {
			t.level = 0;
			continue;
		}
		const float ax = float(x);
		const float ay = float(screen_y(y));
		if (int64_t(strength) * 3 <= 0x5FB40) {
			if (int32_t(now - t.next_smoke) >= 0) {
				// (The number 0x400024: 64 higher; its grey 25 + 345 · strength / 196000, 0x6019DA..0x601A06.)
				smoke(save, battle, ax, ay, now, uint8_t(int64_t(strength) * 345 / 196000 + 0x19), 0x40);
				t.next_smoke = now + 200 + uint32_t(int64_t(strength) * 1200 / 196000);
			}
		}
		const int level = int64_t(strength) * 3 < 0x2FDA0 ? 2 - int(int64_t(strength) * 6 / 196000) : 0;
		if (level != t.level) {
			t.level = level;
			t.start = now;
		}
		if (t.level == 0) {
			continue;
		}
		if (const Anim* a = anim(kTowerFire[t.level - 1])) {
			const uint32_t fps = std::max<uint32_t>(a->lcr.fps, 1);
			const size_t n = std::max<size_t>(a->lcr.directions[0].size(), 1);
			const size_t frame = size_t(uint64_t(now - t.start) * fps / 1000) % n;  // It burns on.
			draw_frame(*a, 0, int(frame), x - camera_x, top + int(ay) - camera_y, 255, false);
		}
	}
}

// A hit's splinters (0x603656.., 0x5FFB7F: each 0x590610 of class 0x13 with a rand()): its picture `_a` or `_b`
// and its first frame at random (0x5803B0), a speed of rand() % 64 − 32 and rand() % 44 − 22 tenths of a pixel a
// second (0x580520: position + speed · ms / 10000), shaken a little each frame; it floats 3 to 6 s (by eye; the
// game's life isn't known), fading at the end.
void BattleView::add_splinters(float x, float y, int count, uint32_t now) {
	for (int i = 0; i < count && splinters_.size() < kMaxSplinters; ++i) {
		Splinter p;
		p.x = x;
		p.y = y;
		p.vx = float(int(next_random() % 64) - 32) / 10.0f;
		p.vy = float(int(next_random() % 44) - 22) / 10.0f;
		p.start = now;
		p.life = 3000 + next_random() % 3000;
		p.image = int(next_random() % 2);
		p.frame = int(next_random() % kSplinterFrames);
		splinters_.push_back(p);
	}
}

void BattleView::draw_splinters(int camera_x, int camera_y, int top, uint32_t now) {
	for (auto it = splinters_.begin(); it != splinters_.end();) {
		const uint32_t age = now - it->start;
		if (age >= it->life) {
			it = splinters_.erase(it);
			continue;
		}
		SDL_Texture* t = splinter_images_[size_t(it->image)];
		if (t) {
			const float sec = float(age) / 1000.0f;
			const int x = int(it->x + it->vx * sec) - camera_x;
			const int y = top + int(it->y + it->vy * sec) - camera_y;
			const int frame = (it->frame + int(uint64_t(age) * kSplinterFps / 1000)) % kSplinterFrames;
			const SDL_Rect src = {0, frame * kSplinterSize, kSplinterSize, kSplinterSize};
			const SDL_Rect dst = {x - kSplinterSize / 2, y - kSplinterSize / 2, kSplinterSize, kSplinterSize};
			const uint32_t left = it->life - age;
			SDL_SetTextureAlphaMod(t, Uint8(left < 800 ? left * 255 / 800 : 255));
			SDL_RenderCopy(renderer_, t, &src, &dst);
			SDL_SetTextureAlphaMod(t, 255);
		}
		++it;
	}
}

// @fn 0x56DE80 (on the target's figure; its dirty rectangle left out).
void BattleView::flash_mark(const SaveGame& save, size_t battle, uint16_t place, uint32_t now) {
	const int e = scene_entry(save, battle, place);
	if (e < 0) {
		return;
	}
	const uint32_t index = save.battles.get<uint32_t>(size_t(e), 0x4);
	if (index >= save.ships.size()) {
		return;
	}
	flashes_[place] = {2, 0x32, now + 20, p3::data::ship_figure_colour(save, uint16_t(index))};
}

void BattleView::game_drop(uint16_t x, uint16_t y, const RippleView& v) {
	const int sx = int(x) - v.camera_x;
	const int sy = int(y) - v.camera_y + v.top;
	if (sx >= 0 && sx <= v.width && sy >= v.top && sy < v.screen_height) {
		game_ripples_.drop(sx, sy, 0xFF);
	}
}

// The upper part's frame 0 a drop at its middle; 1..4 circles of 16, 32, 64 and 64 points, each 16, 8, 4 and 4 256ths of
// a turn on from a quarter turn, of radii 2, 4, 6 and 8 (the sine / 32768, / 16384, / 10922, / 8192, truncated: its y
// less the up and down part before the · 11 / 17, its x plus the across one in 16 bits); 12 the wreck's pieces (0x12/
// 0xC0, 0x620883: no ripples).
void BattleView::game_sink_drops(const BattleGraph& g, size_t e, int frame, const RippleView& v) {
	const int16_t x = g.get<int16_t>(e, 0xA);
	const int32_t y = g.get<int16_t>(e, 0xE);
	if (frame == 0) {
		game_drop(uint16_t(x), uint16_t(y * 11 / 17), v);
		return;
	}
	if (frame > 4) {
		return;
	}
	static constexpr int kPoints[5] = {0, 16, 32, 64, 64};
	static constexpr int kStep[5] = {0, 16, 8, 4, 4};
	static constexpr int32_t kDivisor[5] = {1, 32768, 16384, 10922, 8192};
	for (int k = 0; k < kPoints[frame]; ++k) {
		const int a = 0x40 + kStep[frame] * k;
		const int32_t up = p3::data::game_sine16(uint8_t(a)) / kDivisor[frame];
		const int32_t across = p3::data::game_sine16(uint8_t(a - 0x40)) / kDivisor[frame];
		game_drop(uint16_t(int16_t(across) + x), uint16_t((y - up) * 11 / 17), v);
	}
}

// The clouds (battle_clouds.hpp): made once for the battle (@fn 0x6107B9 fills its empty slots: 56 at a town, 224 at
// sea, the wind's of then their speed), each stepped every frame by the frame's time (0x580520, from the view's list of
// creatures) and drawn by 0x610709 after the rest (0x588C6C): first every cloud's shadow, its picture black at alpha 50
// down to 40 by its slot, 30 pixels right and 150 down (0x5802F0: P2.cfg's DETAILS 2 or more, the game's 3), then the
// clouds white at alpha 128 down to 100. Their places are the view's pixels, wrapped in the area and 200 more (so that at
// sea, whose view is 0x1E04 · 11 / 17 high, the clouds below it are out of sight). Their look by DETAILS (3: all
// `wolke3`).
void BattleView::draw_clouds(const SaveGame& save, size_t battle, int camera_x, int camera_y, int top,
	int view_width, int view_height, uint32_t now) {
	const BattleGraph& g = save.battles;
	if (cloud_looks_.empty()) {
		return;
	}
	const int kDetails = p3::data::game_options().details;  // P2.cfg's DETAILS (0x5802F8, 0x5803D0).
	const p3::data::CloudRand rand = [this] { return int(next_random()); };
	if (clouds_.empty()) {
		std::vector<uint32_t> variants;
		for (const LcrAnim& look : cloud_looks_) {
			variants.push_back(look.variant);
		}
		clouds_ = p3::data::make_battle_clouds(at_town(save, battle), g.get<uint8_t>(battle, 0x670),
			g.get<uint8_t>(battle, 0x671), variants, kDetails, rand);
		clouds_time_ = now;
	}
	const uint32_t elapsed = now - clouds_time_;
	clouds_time_ = now;
	for (p3::data::BattleCloud& c : clouds_) {
		p3::data::battle_cloud_step(c, elapsed, rand);
	}
	for (int pass = kDetails >= 2 ? 0 : 1; pass < 2; ++pass) {
		for (size_t k = 0; k < clouds_.size(); ++k) {
			const p3::data::BattleCloud& c = clouds_[k];
			const size_t look = c.look < cloud_looks_.size() ? c.look : 0;
			SDL_Texture* image = cloud_images_[look];
			const LcrFrame& f = cloud_looks_[look].directions[0][0];
			if (!image) {
				continue;
			}
			const int x = (c.x >> 16) - (f.anchor_x - f.body.x) - camera_x + (pass == 0 ? 30 : 0);
			const int y = top + (c.y >> 16) - (f.anchor_y - f.body.y) - camera_y + (pass == 0 ? 150 : 0);
			if (x + f.body.w < 0 || x > view_width || y + f.body.h < top || y > top + view_height) {
				continue;
			}
			const SDL_Rect src = {f.body.x, f.body.y, f.body.w, f.body.h};
			const SDL_Rect dst = {x, y, f.body.w, f.body.h};
			const uint8_t grey = pass == 0 ? 0 : 255;
			SDL_SetTextureColorMod(image, grey, grey, grey);
			SDL_SetTextureAlphaMod(image, pass == 0 ? p3::data::battle_cloud_shadow_alpha(int(k)) :
													  p3::data::battle_cloud_alpha(int(k)));
			SDL_RenderCopy(renderer_, image, &src, &dst);
			SDL_SetTextureColorMod(image, 255, 255, 255);
			SDL_SetTextureAlphaMod(image, 255);
		}
	}
}

}  // namespace p3::app
