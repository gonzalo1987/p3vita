#pragma once

// The game's sound object (*0x6CBDB8, made on Miles Sound System) on SDL's
// audio, for the PC and the Vita: its music and atmospheres, MP3 files beside
// the game played as streams with the game's fades (docs/formats/sound.md).
//
// The game keeps two streams of each kind: the atmosphere ([+0x0]) and the one
// fading out ([+0x4]) at the sound's volume; the music ([+0x8]) and the one
// fading out ([+0xC]) at the music's volume; and a building's music ([+0x10])
// at the sound's volume. A stream's volume is 0..127: the option's volume
// (0..127) × its loudness (0..100) / 100, at most 127; heard as that / 127 of
// its samples.

#include <SDL.h>

#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace p3::data {
class Mp3Stream;
struct SoundIni;
struct SoundPcm;
}

namespace p3::app {

// One of the game's loose files (its `path` as the game names it, as «musik\MenueMusic\hauptmenue.mp3») in the first
// of `roots` (folders ending in '/') that has it, the case of its letters not minded (the game's names don't always
// match the files'); "" if none has it.
std::string find_game_file(const std::vector<std::string>& roots, const std::string& path);

class GameSound {
public:
	GameSound();
	~GameSound();
	GameSound(const GameSound&) = delete;
	GameSound& operator=(const GameSound&) = delete;

	// The audio device (44100 Hz, 16 bits, stereo) and the folders with the
	// game's Musik folder. Without a device the sound stays off, as the game
	// without Miles' driver ([+0x68]).
	bool open(std::vector<std::string> roots);
	// The device closed (before SDL_Quit) and everything stopped.
	void close();
	bool on() const { return device_ != 0; }

	// @fn 0x442E90: the options' volumes, 0..127 (P2.CFG LSMUSIK and LSSOUND: [+0x1B8] and [+0x1BC]); the streams
	// playing take theirs at once (the interface's, 0x4C4540, at play_interface).
	void set_volumes(int music, int sound);
	int sound_volume() const { return sound_volume_; }  // [*0x6CC3E8 + 0x23], as the options keep it.
	// @fn 0x441CD0: sound.ini's [Gebaeude] titles ([+0xCC]) and m_BMusicVolumeInBuildings, the level the music goes
	// down to in a building ([+0x1C4]; 2 when 0), read (by p3::data::parse_sound_ini) and kept.
	void set_building_music(std::vector<std::string> titles, int low);

	// @fn 0x4426C0: a piece of music, the game's path, `loudness` 0..100. Not
	// played (0) with the music's volume at 0 unless `force`, nor in a
	// building. With `crossfade` the sound effects stop (part 3), the music
	// playing fades out and the new one starts at its volume, and the
	// atmospheres stop at once; without it the new one fades in from 0 and the
	// atmosphere fades out (the music it replaces, if it hasn't ended, plays
	// on to its end as the game's, which forgets it). `loop`: again and again.
	// Its length in ms, or 0.
	uint32_t play_music(const std::string& path, int loudness, bool crossfade, bool loop, bool force);
	// @fn 0x442A10: an atmosphere from `start_ms` on, again and again: the one
	// playing fades out, the music too (closed), and it fades in from 0. Not
	// played with the sound's volume at 0 or in a building. What is left of it
	// from there (its length − `start_ms`), or 0.
	uint32_t play_atmo(const std::string& path, uint32_t start_ms, int loudness);
	// The videos' volume, 0..127 (P2.CFG LSVIDEO, [+0x1C0]; 80 without it).
	void set_video_volume(int volume) { video_volume_ = volume < 0 ? 0 : volume > 127 ? 127 : volume; }
	// @fn 0x442460: an event video's music (sound.ini [Videos]: its file, and its Volume as `loudness`): with the
	// videos' volume not 0, every sample stopped (and the town view's sounds forgotten), the music and the atmosphere
	// paused (those fading out closed), and it played once at loudness · the videos' volume / 100.
	void play_video_music(const std::string& path, int loudness);
	// @fn 0x4425D0: the video's music stopped and closed; the music paused comes back from 0 with its fade, the
	// atmosphere paused goes on.
	void stop_video_music();
	// @fn 0x442690 (the music director's frame, instead of all else while it plays: 0x42C098): the video's music
	// ended, stopped as above.
	void video_music_check();
	bool video_music() const { return video_music_; }  // [+0x1DF]
	// @fn 0x442D10: every music and atmosphere stopped at once.
	void stop_music();
	// @fn 0x442230: whether a piece of music plays (the ended streams closed first).
	bool music_playing();
	// @fn 0x442C20: what is left of the music playing, in ms (0 without it; 0xFFFFFFFF without sound).
	uint32_t music_left_ms() const;
	// @fn 0x442C60: the length of one of the game's files in ms (0 if it can't be opened or without sound).
	uint32_t file_length_ms(const std::string& path) const;

	// @fn 0x4436E0 (with 1; leave_building, with 0): into a building (its [Gebaeude] title, 0..11): the atmospheres
	// low-passed at 400 Hz (Miles' «LowPass Filter», [+0x1C5]), the effects stopped, its music again and again at the
	// sound's volume (@fn 0x442280: a building's music started, unless one plays), the music playing let down to the
	// building's level, and no new music or atmosphere until out of it.
	void enter_building(int index);
	// Out of it: no filter, the music let down back up to its volume, the building's music stopped (not with the
	// tutorial on: 0x443857), and new music and atmospheres again.
	void leave_building();
	// [+0x1DE]: the tutorial on (its object made, 0x636A84 / 0x636B79; gone, 0x636C45). With it a building's stream
	// (the tutorial's speech) plays once, low-passes the atmospheres, survives leaving a building and is closed by
	// fade() once ended, and the samples play though it holds back the music (0x443192).
	void set_tutorial(bool on) { tutorial_ = on; }
	// @fn 0x442280 with 0xFFFF (from the tutorial's 0x637DF0, a window's speech: tutorial_spa.ini WindowMp3_<i>): the
	// building's stream closed if one plays, then the file `path` (the game's path) in it at the sound's volume (not
	// with the volume 0): as a building's music (start_building_stream).
	void play_speech(const std::string& path);
	// @fn 0x4438A0: the building's stream stopped and closed (a tutorial window shown, 0x637E20; its reset 0x636CF0).
	void stop_building_stream();

	// The sound effects: sound.ini's lists and a reader of the archive's files (the effects' WAVs).
	using FileReader = std::function<bool(const std::string& path, std::vector<uint8_t>& out)>;
	void set_effects(const p3::data::SoundIni& ini, FileReader read);
	// @fn 0x4439B0: a list of sound.ini loaded (its samples can play), as each screen asks for its own when it is made.
	void load_list(int id);
	// @fn 0x443690: its variants' count; 0 without sound or with the list not loaded.
	int list_variants(int id) const;
	// @fn 0x443150: the sample `sample` ([SAMPLEn], of a list loaded) on a free one of the 20 channels, at
	// min(loudness × (sound volume × `volume` / 127) / 100, 127) (`volume` −1: 127; 0: not played) and at `pan`
	// (0..127, 64 the middle; 127 − pan with «Invert stereo»). `world`: a sound of the town (low-passed in a building);
	// `reserve`: its channel kept for it until released; `no_start`: only made ready. Not played without `force` in a
	// building, nor the letters' (6000) while one plays, nor with the 20 channels playing. Its channel, or −1.
	int play_sample(int sample, bool world, bool reserve, int volume, int pan, bool no_start, bool force);
	// @fn 0x4430D0: a channel no longer reserved. stop_sample: stopped (Miles' AIL_stop_sample on its handle, as the
	// church's prayer when it closes).
	void release_sample(int channel);
	void stop_sample(int channel);
	// @fn 0x442130: how many of the 20 channels play. @fn 0x443110: whether the prayer (7100) plays.
	int samples_playing() const;
	bool prayer_playing() const;
	// @fn 0x443940: every channel stopped and released (and the town view's sounds forgotten: `on_stop_samples`, 0x59C010).
	void stop_samples();
	void on_stop_samples(std::function<void()> f) { on_stop_samples_ = std::move(f); }
	// A channel's sample ended (Miles' status 2), its length in ms (0x66A628's total); @fn 0x443000: its volume again
	// (as play_sample's); @fn 0x4438D0: its side again (127 − pan with «Invert stereo»).
	bool sample_done(int channel) const;
	uint32_t sample_ms(int channel) const;
	void set_sample_volume(int channel, int volume);
	void set_sample_pan(int channel, int pan);
	// SWAPSPEAKER ([+0x1DD]): the samples' left and right swapped.
	void set_swap_stereo(bool swap) { swap_stereo_ = swap; }
	// @fn 0x4C45A0: the interface's sounds (*0x6DCCDC): its file `index` (the table 0x6BF118: 0 okbottun_menu.WAV,
	// 1 alleButtons.WAV...) on one of its 4 channels, at the sound's volume (@fn 0x4C4540: its volume, a percentage
	// of 127, set by 0x442E90).
	void play_interface(int index);

	// The Bink videos' sound (binkplay.exe plays it itself, at full volume: the game's sound object has no part in
	// it). bink_begin: its queue emptied and, until bink_end, the game's own sound going on unheard (binkplay.exe has
	// the focus); bink_push: decoded samples (44,100 Hz, interleaved, ±1 at full scale, clamped to 16 bits) queued to
	// play as they come; bink_clear: the queue dropped (a video skipped).
	void bink_begin();
	void bink_push(const float* samples, size_t count, int channels);
	void bink_clear();
	void bink_end();

	// @fn 0x444030: the music director's each frame (0x42C080 → 0x444030): the fades moved on.
	void fade();
	// Each frame, with the game's clock in ms (*0x6DCCF0): the streams that ended closed.
	void update(uint32_t now_ms);

private:
	struct Stream;
	enum Slot { kAtmo, kAtmoFading, kMusic, kMusicFading, kBuilding, kVideo, kSlots };  // ([+0x14] the video's music.)
	static constexpr int kChannels = 20;  // The sound object's sample handles ([+0x18]).
	static constexpr int kInterfaceChannels = 4;  // The interface's ([*0x6DCCDC + 0x4]).
	// A channel of samples: what plays (the audio thread moves `at` and clears `playing`).
	struct Voice {
		std::shared_ptr<const p3::data::SoundPcm> pcm;
		size_t at = 0;
		bool playing = false;
		int volume = 127;
		int pan = 64;
		bool low_pass = false;
		float x1[2] = {}, x2[2] = {}, y1[2] = {}, y2[2] = {};
	};
	// A sample of the lists loaded ([+0x124] its id, [+0x74] its file, [+0x78] its loudness).
	struct Sample {
		std::string file;
		int loudness = 100;
	};
	// A WAV of the archive decoded (kept, the most used, up to kPcmCacheBytes).
	std::shared_ptr<const p3::data::SoundPcm> pcm_of(const std::string& file);
	// The audio thread: a channel's samples added to the mix (it stops at its end).
	void add_voice(Voice& v, int frames);

	static void callback(void* self, Uint8* out, int bytes);
	void mix(int16_t* out, int frames);
	// A stream of the game's file from `start_ms`, or nullptr.
	std::unique_ptr<Stream> open_stream(const std::string& path, uint32_t start_ms = 0) const;
	// Under the device's lock: a stream's volume, its filter.
	void set_volume(Stream& s, int volume);
	void set_filter(Slot slot, bool on);
	// The volume of a loudness at the music's or the sound's volume (0..127).
	static int volume_of(int master, int loudness);
	// The stream of `slot` closed.
	void close_slot(Slot slot);
	// The stream of `from` moved to `to` (closing what `to` had).
	void move_slot(Slot from, Slot to);
	// @fn 0x442180: the music, the atmosphere and a building's music that ended closed (and the forgotten music).
	void reap();
	// 0x442280's common part, the building's stream `s` (opened) started: the atmospheres low-passed with the tutorial
	// on, the music let down to music_low_ and left there, no new music or atmosphere ([+0x1E0]); again and again
	// unless the tutorial is on.
	void start_building_stream(std::unique_ptr<Stream> s, const std::string& path);
	// What leaving a building does to the streams (0x4436E0 with 0): no filter, the music let down back up.
	void lift_building();
	// The building's stream ended by itself (closed by reap or fade): with the tutorial on, the fixes' lift.
	void speech_ended();
	// With P3VITA_SOUND_LOG in the environment (on the PC, to check the music director): what plays, on stderr.
	void log(const std::string& what, const std::string& path, int loudness, uint32_t ms) const;

	SDL_AudioDeviceID device_ = 0;
	std::vector<std::string> roots_;
	int music_volume_ = 0;  // [+0x1B8]
	int sound_volume_ = 0;  // [+0x1BC]
	int video_volume_ = 80;  // [+0x1C0]
	bool video_music_ = false;  // [+0x1DF]
	std::vector<std::string> building_titles_;  // [+0xCC]
	mutable std::map<std::string, uint32_t> lengths_;  // file_length_ms's, by the game's path.
	std::unique_ptr<Stream> streams_[kSlots];
	// Pieces of music replaced without a fade before their end: on to their end.
	std::vector<std::unique_ptr<Stream>> forgotten_;
	// Their loudness ([+0x1D8], [+0x1D9], [+0x1DA], [+0x1DB]) and the times their fades last moved ([+0x1C8],
	// [+0x1CC], [+0x1D0], [+0x1D4]).
	int loudness_[kSlots] = {};
	uint32_t fade_time_[kSlots] = {};
	bool atmo_fade_ = false;  // [+0x1C6]
	bool music_fade_ = false;  // [+0x1C7]
	bool music_out_closes_ = true;  // [+0x1DC]: the music fading out ends closed, else at `music_low_` ([+0x1C4]).
	int music_low_ = 2;
	bool filtered_ = false;  // [+0x1C5]: in a building, the atmospheres low-passed.
	bool in_building_ = false;  // [+0x1E0]: a building's music plays: no new music or atmosphere.
	bool tutorial_ = false;  // [+0x1DE]
	// The effects: sound.ini's lists, the lists loaded and their samples, the channels.
	std::map<int, std::vector<std::pair<int, Sample>>> ini_lists_;  // By list: its samples' ids and files.
	std::map<int, int> loaded_lists_;  // [+0x12C]: a list's variants' count.
	std::map<int, Sample> samples_;  // [+0x124]..: the samples of the lists loaded.
	FileReader read_file_;
	std::list<std::pair<std::string, std::shared_ptr<const p3::data::SoundPcm>>> pcm_cache_;
	size_t pcm_cache_bytes_ = 0;
	Voice voices_[kChannels];
	int voice_sample_[kChannels] = {};  // [+0x7C]: each channel's sample id.
	bool reserved_[kChannels] = {};  // [+0x18C]
	bool world_[kChannels] = {};  // [+0x1A0]
	Voice interface_[kInterfaceChannels];
	bool swap_stereo_ = false;  // [+0x1DD]
	std::function<void()> on_stop_samples_;
	uint32_t now_ = 0;
	bool log_ = false;
	bool bink_ = false;  // A Bink plays: only its sound heard.
	std::vector<int16_t> bink_queue_;  // Its samples to play (stereo), from bink_at_ on.
	size_t bink_at_ = 0;
	std::vector<int16_t> scratch_;  // The audio thread's decoded samples.
	std::vector<int32_t> sum_;
};

}  // namespace p3::app
