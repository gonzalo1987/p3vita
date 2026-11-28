#include "bink_player.hpp"

#include <algorithm>
#include <cstdio>

#include "audio.hpp"

namespace p3::app {

namespace {

constexpr int kRate = 44100;  // The sound object's mixer (the game's Binks are all at 44,100 Hz).
constexpr uint32_t kDecodeBudgetMs = 30;  // At most so long decoding late frames in one of the viewer's frames.

}  // namespace

BinkPlayer::BinkPlayer(SDL_Renderer* renderer, GameSound& sound)
    : renderer_(renderer), sound_(sound), log_(SDL_getenv("P3VITA_SOUND_LOG") != nullptr) {}

BinkPlayer::~BinkPlayer() {
	if (texture_) {
		SDL_DestroyTexture(texture_);
	}
}

bool BinkPlayer::start(std::vector<std::string> files, uint32_t now, std::function<void(uint32_t)> on_end) {
	if (file_) {
		finish(now);
	}
	files_ = std::move(files);
	index_ = 0;
	on_end_ = std::move(on_end);
	start_ = now;
	sound_.bink_begin();
	if (!open_next(now)) {
		sound_.bink_end();
		on_end_ = {};
		return false;
	}
	return true;
}

bool BinkPlayer::open_next(uint32_t now) {
	file_.reset();
	video_.reset();
	audio_.reset();
	for (; index_ < files_.size(); ++index_) {
		auto file = p3::data::BinkFile::open(files_[index_]);
		if (!file || file->frames() == 0) {
			continue;
		}
		if (!texture_ || texture_w_ != file->width() || texture_h_ != file->height()) {
			if (texture_) {
				SDL_DestroyTexture(texture_);
			}
			texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_IYUV, SDL_TEXTUREACCESS_STREAMING, file->width(),
			                             file->height());
			texture_w_ = file->width();
			texture_h_ = file->height();
			if (!texture_) {
				continue;
			}
		}
		video_ = std::make_unique<p3::data::BinkVideo>(file->width(), file->height());
		const auto& tracks = file->audio_tracks();
		// binkplay.exe plays the first track (its /T, not given); only the real DFT's, at the mixer's rate.
		if (!tracks.empty() && tracks[0].rate == kRate && !tracks[0].dct()) {
			audio_ = std::make_unique<p3::data::BinkAudio>(tracks[0].rate, tracks[0].channels());
		}
		file_ = std::move(file);
		decoded_ = 0;
		file_start_ = now;
		if (log_) {
			std::fprintf(stderr, "bink %s: %d x %d, %d frames at %u/%u, %s\n", files_[index_].c_str(), file_->width(),
			             file_->height(), file_->frames(), file_->fps_num(), file_->fps_den(),
			             audio_ ? "with its sound" : "no sound");
		}
		return true;
	}
	return false;
}

void BinkPlayer::finish(uint32_t now) {
	file_.reset();
	video_.reset();
	audio_.reset();
	sound_.bink_end();
	if (log_) {
		std::fprintf(stderr, "bink ended after %u ms\n", now - start_);
	}
	if (auto f = std::move(on_end_)) {
		on_end_ = {};
		f(now - start_);
	}
}

void BinkPlayer::next(uint32_t now) {
	if (!file_) {
		return;
	}
	sound_.bink_clear();
	++index_;
	if (!open_next(now)) {
		finish(now);
	}
}

void BinkPlayer::stop(uint32_t now) {
	if (file_) {
		finish(now);
	}
}

void BinkPlayer::step(uint32_t now) {
	while (file_) {
		const uint64_t elapsed = now - file_start_;
		const uint64_t per_den = uint64_t(1000) * file_->fps_den();
		const int frames = file_->frames();
		// The frame due: frame f shows from f / fps on; the file ends once its last one has had its time.
		if (elapsed * file_->fps_num() >= uint64_t(frames) * per_den) {
			while (decoded_ < frames && file_->read_frame(decoded_, packet_)) {  // (Its sound, if not all queued yet.)
				if (audio_ && packet_.audio_size[0] >= 4) {
					samples_.clear();
					audio_->decode(packet_.data.data() + packet_.audio_offset[0], packet_.audio_size[0], samples_);
					sound_.bink_push(samples_.data(), samples_.size(), audio_->channels());
				}
				++decoded_;
			}
			++index_;
			if (!open_next(now)) {
				finish(now);
				return;
			}
			continue;
		}
		const int due = int(std::min<uint64_t>(elapsed * file_->fps_num() / per_den, uint64_t(frames - 1)));
		const uint32_t began = SDL_GetTicks();
		bool fresh = false;
		while (decoded_ <= due) {
			if (!file_->read_frame(decoded_, packet_)) {
				decoded_ = frames;  // A file cut short: its end.
				break;
			}
			if (audio_ && packet_.audio_size[0] >= 4) {
				samples_.clear();
				audio_->decode(packet_.data.data() + packet_.audio_offset[0], packet_.audio_size[0], samples_);
				sound_.bink_push(samples_.data(), samples_.size(), audio_->channels());
			}
			video_->decode(packet_.data.data() + packet_.video_offset, packet_.video_size);
			++decoded_;
			fresh = true;
			if (SDL_GetTicks() - began > kDecodeBudgetMs) {
				break;  // The rest in the next frames (the picture lags a little rather than the viewer stopping).
			}
		}
		if (fresh && texture_) {
			SDL_UpdateYUVTexture(texture_, nullptr, video_->plane(0), video_->stride(0), video_->plane(1),
			                     video_->stride(1), video_->plane(2), video_->stride(2));
		}
		return;
	}
}

void BinkPlayer::draw(int screen_w, int screen_h) {
	SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
	SDL_RenderClear(renderer_);
	if (!file_ || !texture_ || decoded_ == 0) {
		return;
	}
	const float scale = std::min(screen_w / 640.f, screen_h / 480.f);
	const int w = int(texture_w_ * scale + 0.5f);
	const int h = int(texture_h_ * scale + 0.5f);
	const SDL_Rect dst = {(screen_w - w) / 2, (screen_h - h) / 2, w, h};
	SDL_RenderCopy(renderer_, texture_, nullptr, &dst);
}

}  // namespace p3::app
