#pragma once

// The Bink videos on the screen as the game's binkplay.exe plays them (docs/formats/bink.md): the introduction
// (0x4636A5..0x463840: Intro_1.bik, Intro_2.bik and Intro_3.bik one after the other, stretched to the screen) and
// the Alderman's end (0x46A5C6..0x46A7DA: sound.cp0 at its size), each on black. The game waits for binkplay.exe
// (WaitForSingleObject) with its own window hidden: the viewer runs nothing else while one plays. binkplay.exe's
// controls (its window's WM_CHAR, 0x401B35): '.' the next file (its [0x442BA4], also set at a file's last frame),
// Escape all ended, space and Enter the pause (taken away by /u1, on both of the game's command lines); here a tap or
// X the next file, Circle or Start all ended. Its sound through the game's sound object's mixer (GameSound::bink_*),
// at full volume as binkplay.exe's own, the game's sound going on unheard meanwhile.

#include <SDL.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "p3data/bink.hpp"

namespace p3::app {

class GameSound;

class BinkPlayer {
public:
	BinkPlayer(SDL_Renderer* renderer, GameSound& sound);
	~BinkPlayer();
	BinkPlayer(const BinkPlayer&) = delete;
	BinkPlayer& operator=(const BinkPlayer&) = delete;

	// The files (paths on disk) played one after another from `now`, those that can't be opened passed by; false if
	// none can. `on_end`, if given, is called once they have all ended, with the time they took in ms.
	bool start(std::vector<std::string> files, uint32_t now, std::function<void(uint32_t)> on_end = {});
	// binkplay.exe's '.': on to the next file (its sound cut). Its Escape: all ended.
	void next(uint32_t now);
	void stop(uint32_t now);
	// Each frame: the frames due decoded (those it is late for decoded without being shown: each needs the one
	// before), their sound queued; past a file's last frame the next file.
	void step(uint32_t now);
	bool playing() const { return file_ != nullptr; }
	// Black, and the picture at the scale of the game's 640 × 480 screen fitted to `screen_w` × `screen_h`, in the
	// middle.
	void draw(int screen_w, int screen_h);

private:
	// files_[index_] or the first after it that opens, from `now`; false past the last.
	bool open_next(uint32_t now);
	void finish(uint32_t now);

	SDL_Renderer* renderer_;
	GameSound& sound_;
	std::vector<std::string> files_;
	size_t index_ = 0;
	std::function<void(uint32_t)> on_end_;
	uint32_t start_ = 0;       // When the first file began.
	uint32_t file_start_ = 0;  // When this file began.
	std::unique_ptr<p3::data::BinkFile> file_;
	std::unique_ptr<p3::data::BinkVideo> video_;
	std::unique_ptr<p3::data::BinkAudio> audio_;
	int decoded_ = 0;  // This file's frames decoded.
	p3::data::BinkFile::Packet packet_;
	std::vector<float> samples_;
	SDL_Texture* texture_ = nullptr;
	int texture_w_ = 0;
	int texture_h_ = 0;
	bool log_ = false;
};

}  // namespace p3::app
