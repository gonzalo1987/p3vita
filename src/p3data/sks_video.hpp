#pragma once

// The event videos (Videos\*.sks beside the game, «SK10»; the game plays them with its Vto.dll and the Intel JPEG
// library ijl11.dll): a head of 0x20 bytes («SK10», then its width, height, frames a second and frames' count as
// 32-bit numbers, then zeros), the frames' table (for each its offset and size in the file, 8 bytes), then the frames,
// each a JPEG (JFIF) picture. All 32 are 400 × 300 at 15 frames a second (docs/formats/sound.md, «The event videos»).

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace p3::data {

class SksVideo {
public:
	// The video at `path`, its head and table read (its frames read one by one as they are asked for); nullptr if it
	// can't be opened or isn't one.
	static std::unique_ptr<SksVideo> open(const std::string& path);
	~SksVideo();
	SksVideo(const SksVideo&) = delete;
	SksVideo& operator=(const SksVideo&) = delete;

	int width() const { return width_; }
	int height() const { return height_; }
	int fps() const { return fps_; }
	int frames() const { return int(table_.size()); }
	// The frame `index` decoded into `rgba` (width · height · 4 bytes, rows from the top); false if it can't be read
	// or decoded.
	bool frame(int index, std::vector<uint8_t>& rgba);

private:
	SksVideo() = default;
	std::FILE* file_ = nullptr;
	int width_ = 0;
	int height_ = 0;
	int fps_ = 0;
	std::vector<std::pair<uint32_t, uint32_t>> table_;
	std::vector<uint8_t> jpeg_;
};

}  // namespace p3::data
