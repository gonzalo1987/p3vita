#pragma once

// An event video on the screen as the game's Vto.dll plays it into its window's texture (the window *0x6CC7E8:
// 0x46AA40..0x46AAA6 SKDN_InitVideo, SKDN_GetVideoInfos, SKDN_StartVideo and a texture of its size; 0x46AD32
// SKDN_RenderVideoFrame each frame; 0x46AC6F, 0x46AD47 SKDN_CloseVideo). Vto.dll's timing (its 0x10001580): the frame
// due is (now − its start) / (1000 / its frames a second), those it was too late for skipped; past the last one it
// is held, then the end. (Its clock is put back when the frame due is past those its file has read, a wait that
// doesn't come with the file at hand.) The video's music is the sound's (GameSound::play_video_music).

#include <SDL.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace p3::data {
class SksVideo;
}

namespace p3::app {

class VideoPlayer {
public:
	explicit VideoPlayer(SDL_Renderer* renderer);
	~VideoPlayer();
	VideoPlayer(const VideoPlayer&) = delete;
	VideoPlayer& operator=(const VideoPlayer&) = delete;

	// SKDN_InitVideo, SKDN_GetVideoInfos, SKDN_StartVideo: the video at `path` (a file on disk) opened, its texture
	// made, started at `now`; false if it can't be (the game's window then goes on without it: [+0x380] 0).
	bool start(const std::string& path, uint32_t now);
	// SKDN_RenderVideoFrame: 0 a new frame put in the texture, 50 none due yet, 100 the end (the video closed, as the
	// game's 0x46AD47 does on it).
	enum : int { kNewFrame = 0, kSame = 50, kEnd = 100 };
	int step(uint32_t now);
	// SKDN_CloseVideo and the texture freed.
	void close();
	bool playing() const { return video_ != nullptr; }
	SDL_Texture* texture() const { return texture_; }
	int width() const;
	int height() const;

private:
	SDL_Renderer* renderer_;
	std::unique_ptr<p3::data::SksVideo> video_;
	SDL_Texture* texture_ = nullptr;
	uint32_t start_ = 0;
	int last_ = -1;  // The frame shown last (Vto.dll's [+0xF4]).
	std::vector<uint8_t> rgba_;
};

}  // namespace p3::app
