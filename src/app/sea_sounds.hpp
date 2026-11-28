#pragma once

// The sea map's sounds (*0x6CBDD8's [+0x2B28..+0x2D14]; docs/formats/sound.md, «The sea map's sounds»): the click on
// a ship chosen (the list 1000), the alarm of a ship in sight (2000), the weather's objects in view (the storms 3000,
// the calms 3100 without files, the icebergs 3200), the ships in view (4000) and the birds (5000, which nothing asks
// for). Each kind but the click keeps up to 4 sounds, each with what asked for it (a ship's, a weather slot's number)
// so that the same one isn't asked again while it lasts and a wait after it; those of the weather and the ships take
// their volume and side by where they are from the view's middle, again while the view moves.
//
// The game's random numbers here are the world's rand() (0x459790 takes one each time it is called, whatever it
// does): the viewer's are its own, as the music's (roadmap, section 8).

#include <array>
#include <cstdint>
#include <string>

namespace p3::app {

class GameSound;

class SeaSounds {
public:
	explicit SeaSounds(GameSound& sound);

	// scrollmaps.ini's [Navmap0] PanDist and VolDist ([+0x2B30], [+0x2B34]: 0x44A9D6..0x44AA31, the sea map made).
	void configure(const std::string& scrollmaps_ini);
	// 0x44AA20..0x44AAC6 (the sea map made): sound.ini's lists 1000, 2000, 3000, 4000 and 5000 loaded.
	void load_lists();
	// 0x449994..0x4499AA (the sea map made): every kind's count and the alarm's mark cleared.
	void reset();

	// The view: its left top in the map's pixels ([+0x29E4], [+0x29E6]), its size ([+0x2C], [+0x30]) and its top on
	// the screen ([+0x18]); with its place changed, the next update() moves the sounds' volume and side ([+0x2B28],
	// set where the frame scrolls the map, 0x44E7D6, after that frame's update).
	void set_view(int x, int y, int width, int height, int top);

	// @fn 0x459790: a sound of the kind `kind` asked for by `id` at the map's point (x, y): 1 a ship chosen by a click
	// (0x45101B: every sample stopped, a variant of 1000 at the sound's volume as its volume, in the middle; not while
	// an alarm sounds); 2 the alarm of a ship in sight (0x50D2B0: 2000 at 127 in the middle, the mark of an alarm
	// sounding set; asked while one sounds, kept in a list of 4 that nothing reads, as the game's); 3 a weather's
	// object in view (0x459527: the list (30 + `sub`) · 100 by its distance, reserved); 4 a ship in view (0x451DD4:
	// 4000 by its distance); 5 the birds (5000: no caller in the game). The kinds 2..4 each up to 4 at once, not
	// again for the same `id` until its end: its length and 10 s for the alarm, 6 s for the weather, 4 s and a random
	// part of 2 s for a ship; those past their end released first.
	// @skip 0x45A1D7..0x45A445 (its kind 5): nothing calls it; it would write its end and distance into the next
	// entry (0x45A394 counts it first), a bug with no effect.
	// `world_rand`: the world's rand() the engine already took for it (the alarm: SaveGame::sea_alarm), else −1 (the
	// viewer's own).
	void play(int kind, uint16_t id, int x, int y, int sub, uint32_t now, int world_rand = -1);

	// @fn 0x45A470 (the sea map's frame first, 0x44DCFC): the alarm's mark cleared once none of its sounds plays;
	// with the view moved since the last frame, the weather's and the ships' sounds' volume and side again.
	void update(uint32_t now);

private:
	// One sound of a kind ([+0x2B54] + 0x40 · (kind − 1) + 0x10 · n): its channel, its point, what asked for it, its
	// end ([+0xC]; the click's, when it began). (Its [+0x8], the squared sum of its point and the view's middle, is
	// written and never read.)
	struct Entry {
		int channel = -1;
		uint16_t x = 0;  // (Read as unsigned 16 bits by 0x45A5F0.)
		uint16_t y = 0;
		uint16_t id = 0;
		uint32_t end = 0;
	};
	struct Kind {
		std::array<Entry, 4> entries{};
		int count = 0;  // [+0x2B44] + 2 · (kind − 1)
	};

	// @fn 0x45A5F0: the volume (127 − the squared distance · 127 / VolDist², 0 past it) and the side (dx · 64 /
	// PanDist + 64, 0..127) of a point from the view's middle (its y less the view's top).
	void volume_and_pan(const Entry& e, int& volume, int& pan) const;
	// The game's 0x459994..: a kind's entry asked for by `id` still playing; else those past their end released and
	// taken out. False when it is the same one or the 4 are taken.
	bool make_room(Kind& k, uint16_t id, uint32_t now);
	// rand() / 32768.0 (0x66CB34) as a float, from the viewer's own generator (MSVC's rand()).
	float chance();

	GameSound& sound_;
	int pan_distance_ = 500;  // [+0x2B30]
	int volume_distance_ = 750;  // [+0x2B34]
	int view_x_ = 0, view_y_ = 0, view_w_ = 0, view_h_ = 0, view_top_ = 0;
	bool moved_ = false;  // [+0x2B28]
	bool view_set_ = false;
	bool alarm_ = false;  // [+0x2D14]: an alarm sounds (the other kinds wait).
	int alarms_waiting_ = 0;  // [+0x2B50]: the alarms asked for while one sounded (their list, [+0x2CD8], not read).
	Kind kinds_[5];
	uint32_t seed_ = 1;
};

}  // namespace p3::app
