#include "video_player.hpp"

#include "p3data/sks_video.hpp"

namespace p3::app {

VideoPlayer::VideoPlayer(SDL_Renderer* renderer) : renderer_(renderer) {}

VideoPlayer::~VideoPlayer() {
	close();
}

bool VideoPlayer::start(const std::string& path, uint32_t now) {
	close();
	video_ = p3::data::SksVideo::open(path);
	if (!video_ || video_->frames() == 0 || video_->fps() <= 0) {
		video_.reset();
		return false;
	}
	texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, video_->width(),
		video_->height());
	if (!texture_) {
		video_.reset();
		return false;
	}
	start_ = now;
	last_ = -1;
	return true;
}

int VideoPlayer::step(uint32_t now) {
	if (!video_) {
		return kEnd;
	}
	const uint32_t per = uint32_t(1000 / video_->fps());  // (Vto.dll's [+0x58].)
	int frame = per != 0 ? int((now - start_) / per) : video_->frames();
	bool end = false;
	if (frame >= video_->frames()) {
		frame = video_->frames() - 1;  // (The last one held: shown if it wasn't.)
		end = true;
	}
	if (frame <= last_) {
		if (end) {
			close();
			return kEnd;
		}
		return kSame;
	}
	last_ = frame;
	if (video_->frame(frame, rgba_)) {
		SDL_UpdateTexture(texture_, nullptr, rgba_.data(), video_->width() * 4);
	}
	return kNewFrame;
}

void VideoPlayer::close() {
	video_.reset();
	if (texture_) {
		SDL_DestroyTexture(texture_);
		texture_ = nullptr;
	}
}

int VideoPlayer::width() const {
	return video_ ? video_->width() : 0;
}

int VideoPlayer::height() const {
	return video_ ? video_->height() : 0;
}

}  // namespace p3::app
