#include "sea_sounds.hpp"

#include <SDL.h>

#include "audio.hpp"
#include "p3data/game_fixes.hpp"
#include "p3data/sound.hpp"

namespace p3::app {

namespace {

constexpr int kClickList = 1000;
constexpr int kAlarmList = 2000;
constexpr int kShipList = 4000;
constexpr int kBirdList = 5000;
constexpr int kIcebergList = 3200;

// _ftol (0x639C28): towards 0.
int ftol(double v) { return int(v); }

}  // namespace

SeaSounds::SeaSounds(GameSound& sound) : sound_(sound) { seed_ = SDL_GetTicks() | 1; }

void SeaSounds::configure(const std::string& scrollmaps_ini) {
	pan_distance_ = p3::data::ini_int(scrollmaps_ini, "Navmap0", "PanDist", 0);
	volume_distance_ = p3::data::ini_int(scrollmaps_ini, "Navmap0", "VolDist", 0);
}

void SeaSounds::load_lists() {
	for (int list : {kClickList, kAlarmList, 3000, kShipList, kBirdList}) {
		sound_.load_list(list);
	}
	// The icebergs' (3200), which the game never loads: heard only with the fixes on (play).
	sound_.load_list(kIcebergList);
}

void SeaSounds::reset() {
	for (Kind& k : kinds_) {
		k = Kind{};
	}
	alarm_ = false;
	alarms_waiting_ = 0;
}

void SeaSounds::set_view(int x, int y, int width, int height, int top) {
	if (view_set_ && (x != view_x_ || y != view_y_)) {
		moved_ = true;
	}
	view_set_ = true;
	view_x_ = x;
	view_y_ = y;
	view_w_ = width;
	view_h_ = height;
	view_top_ = top;
}

float SeaSounds::chance() {
	seed_ = seed_ * 214013u + 2531011u;
	return float(int((seed_ >> 16) & 0x7FFF)) / 32768.0f;
}

void SeaSounds::volume_and_pan(const Entry& e, int& volume, int& pan) const {
	const int dx = int(e.x) - view_w_ / 2 - view_x_;
	const int dy = int(e.y) - view_h_ / 2 - view_y_ - view_top_;
	const uint32_t d2 = uint32_t(dy * dy + dx * dx);
	const uint32_t far = uint32_t(volume_distance_ * volume_distance_);
	const int lost = far != 0 ? int(d2 * 127u / far) : 127;
	volume = lost >= 127 ? 0 : 127 - lost;
	pan = pan_distance_ != 0 ? dx * 64 / pan_distance_ + 64 : 64;
	pan = pan < 0 ? 0 : pan > 127 ? 127 : pan;
}

bool SeaSounds::make_room(Kind& k, uint16_t id, uint32_t now) {
	for (int i = 0; i < k.count; ++i) {
		if (k.entries[size_t(i)].id == id && now < k.entries[size_t(i)].end) {
			return false;
		}
	}
	int kept = 0;
	for (int i = 0; i < k.count; ++i) {
		Entry& e = k.entries[size_t(i)];
		if (e.end <= now) {
			sound_.release_sample(e.channel);
			continue;
		}
		k.entries[size_t(kept++)] = e;
	}
	k.count = kept;
	return k.count != 4;
}

void SeaSounds::play(int kind, uint16_t id, int x, int y, int sub, uint32_t now, int world_rand) {
	// (The game's rand() comes first, whatever follows: the engine's when it took it.)
	const float f = world_rand >= 0 ? float(world_rand) / 32768.0f : chance();
	if (kind < 1 || kind > 4) {
		return;  // (5: no caller; see the header.)
	}
	Kind& k = kinds_[kind - 1];
	auto variant = [&](int list) { return ftol(double(float(sound_.list_variants(list))) * double(f)); };
	auto take = [&](Entry& e) {
		e.x = uint16_t(x);
		e.y = uint16_t(y);
		e.id = id;
	};
	switch (kind) {
	case 1: {
		if (alarm_) {
			return;
		}
		sound_.stop_samples();
		Entry& e = k.entries[size_t(k.count)];  // ([+0x2B44] never grows: always the first.)
		take(e);
		const int v = variant(kClickList);
		e.channel = sound_.play_sample(kClickList + v, false, false, sound_.sound_volume(), 0x40, false, false);
		if (e.channel >= 0) {
			e.end = now;
		}
		return;
	}
	case 2: {
		if (alarm_) {
			if (alarms_waiting_ < 4) {
				++alarms_waiting_;
			}
			return;
		}
		if (!make_room(k, id, now)) {
			return;
		}
		Entry& e = k.entries[size_t(k.count)];
		take(e);
		const int v = variant(kAlarmList);
		e.channel = sound_.play_sample(kAlarmList + v, false, false, -1, 0x40, false, false);
		if (e.channel < 0) {
			return;
		}
		e.end = now + sound_.sample_ms(e.channel) + 10000;
		++k.count;
		alarm_ = true;
		return;
	}
	case 3:
	case 4: {
		if (alarm_ || !make_room(k, id, now)) {
			return;
		}
		Entry& e = k.entries[size_t(k.count)];
		take(e);
		int volume = 0;
		int pan = 64;
		volume_and_pan(e, volume, pan);
		const int list = kind == 3 ? (sub + 30) * 100 : kShipList;
		// (The game's bug: the icebergs' list isn't loaded, so nothing is heard, 0 variants and no sample.)
		const bool loaded = list != kIcebergList || p3::data::fix_game_bugs();
		const int v = loaded ? variant(list) : 0;
		if (volume == 0 || !loaded) {
			return;
		}
		e.channel = sound_.play_sample(list + v, false, kind == 3, volume, pan, false, false);
		if (e.channel < 0) {
			return;
		}
		const uint32_t length = sound_.sample_ms(e.channel);
		e.end = kind == 3 ? now + length + 6000
						  : now + uint32_t(ftol(double(f) * 2000.0 + double(float(length)) + 4000.0) & 0xFFFF);
		++k.count;
		return;
	}
	default:
		return;
	}
}

void SeaSounds::update(uint32_t now) {
	(void)now;
	if (alarm_) {
		const Kind& k = kinds_[1];
		int i = 0;
		while (i < k.count && sound_.sample_done(k.entries[size_t(i)].channel)) {
			++i;
		}
		if (i == k.count) {
			alarm_ = false;
		}
	}
	if (moved_) {
		for (int kind : {3, 4}) {
			const Kind& k = kinds_[kind - 1];
			for (int i = 0; i < k.count; ++i) {
				int volume = 0;
				int pan = 64;
				volume_and_pan(k.entries[size_t(i)], volume, pan);
				sound_.set_sample_volume(k.entries[size_t(i)].channel, volume);
				sound_.set_sample_pan(k.entries[size_t(i)].channel, pan);
			}
		}
	}
	moved_ = false;  // (0x44DD0B, after it.)
}

}  // namespace p3::app
