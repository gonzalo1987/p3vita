#pragma once

// Bink video files (RAD Game Tools' Bink 1, revision «i»): the game's introduction (Intro_1.bik, Intro_2.bik and
// Intro_3.bik beside the game, which it plays with binkplay.exe when it starts: 0x4636A5..0x463840) and the
// Alderman's end (sound.cp0, a Bink under another name: the event videos' window's code 0x25, 0x46A5C6..0x46A7DA).
// The game has no decoder of its own (binkplay.exe holds RAD's); this one is written from the format's public
// description, with the tables taken out of binkplay.exe (bink_tables.inc) and the rounding it does read there:
// its IDCTs 0x41D610 (8 × 8), 0x41DA30 (8 × 8 drawn as 16 × 16) and 0x41DEA0 (added to the block moved), which
// dequantize as they go, round each row's sums by (x + 0x7F) >> 8 and keep the low byte (no clamping). The format:
// docs/formats/bink.md.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace p3::data {

struct BinkAudioTrack {
	uint32_t max_size = 0;  // The largest decoded packet, in bytes.
	uint16_t rate = 0;
	uint16_t flags = 0;  // 0x4000 16 bits, 0x2000 stereo, 0x1000 a DCT (else a real DFT).
	uint32_t id = 0;
	int channels() const { return (flags & 0x2000) ? 2 : 1; }
	bool dct() const { return (flags & 0x1000) != 0; }
};

// The container: its head (after «BIK» and the revision letter: the file's size less 8, the frames, the largest
// frame, the frames again, width, height, frames a second as a fraction, the video's flags, the audio tracks; each
// track's largest decoded size, its rate and flags, its id), then the frames' offsets (one more than the frames; bit
// 0 a key frame), then the frames: each its audio tracks' packets (a size, then so many bytes), then its video.
class BinkFile {
public:
	// The file at `path`, its head and offsets read (its frames read one by one as they are asked for); nullptr if it
	// can't be opened or isn't a Bink 1 of a revision this reads («i», no alpha plane).
	static std::unique_ptr<BinkFile> open(const std::string& path);
	~BinkFile();
	BinkFile(const BinkFile&) = delete;
	BinkFile& operator=(const BinkFile&) = delete;

	int width() const { return width_; }
	int height() const { return height_; }
	uint32_t fps_num() const { return fps_num_; }
	uint32_t fps_den() const { return fps_den_; }
	int frames() const { return int(offsets_.size()) - 1; }
	uint32_t video_flags() const { return video_flags_; }
	const std::vector<BinkAudioTrack>& audio_tracks() const { return tracks_; }
	bool key_frame(int index) const { return (offsets_[index] & 1) != 0; }

	// A frame's packet: its bytes (with zeros after them, for the bit readers), each audio track's part (an offset
	// and a size in `data`, the size 0 if the frame has none) and its video part.
	struct Packet {
		std::vector<uint8_t> data;
		std::vector<size_t> audio_offset;
		std::vector<size_t> audio_size;
		size_t video_offset = 0;
		size_t video_size = 0;
	};
	// Frame `index` read into `out`; false if it can't be read or its parts don't fit in it.
	bool read_frame(int index, Packet& out);

private:
	BinkFile() = default;
	std::FILE* file_ = nullptr;
	uint32_t revision_ = 0;
	int width_ = 0;
	int height_ = 0;
	uint32_t fps_num_ = 0;
	uint32_t fps_den_ = 1;
	uint32_t video_flags_ = 0;
	std::vector<BinkAudioTrack> tracks_;
	std::vector<uint32_t> offsets_;
};

// The video: three planes (Y, then Cb and Cr at half the size each way), each in 8 × 8 blocks of ten types read with
// the help of nine bundles of values (the block types, the 16 × 16 blocks' types, the colours, the patterns, the
// motion's x and y, the intra and inter DCs, the runs), each bundle with its Huffman tree.
class BinkVideo {
public:
	BinkVideo(int width, int height);
	~BinkVideo();
	BinkVideo(const BinkVideo&) = delete;
	BinkVideo& operator=(const BinkVideo&) = delete;

	// A frame's video part decoded (`data` followed by at least 8 readable bytes); false if it isn't right (what was
	// decoded of it stays).
	bool decode(const uint8_t* data, size_t size);
	// The last frame decoded: plane 0 Y, 1 Cb, 2 Cr; their rows `stride(plane)` bytes apart (the planes are as large
	// as their blocks: the width and height rounded up to 8 for Y, to 16 for the others, which are half).
	const uint8_t* plane(int p) const { return planes_[cur_][p].data(); }
	int stride(int p) const { return p ? cstride_ : ystride_; }
	int width() const { return width_; }
	int height() const { return height_; }

	struct Context;

private:
	int width_;
	int height_;
	int ystride_;
	int cstride_;
	int cur_ = 0;
	std::vector<uint8_t> planes_[2][3];
	std::unique_ptr<Context> ctx_;
};

// The audio of a track decoded with a real DFT (the flag 0x1000 off, as every Bink of the game): blocks of 2048
// (below 22,050 Hz 512, below 44,100 1024) coefficients a channel, the channels together in one transform of the
// samples interleaved, their last sixteenth overlapped with the next block's start.
class BinkAudio {
public:
	BinkAudio(int rate, int channels);
	~BinkAudio();
	BinkAudio(const BinkAudio&) = delete;
	BinkAudio& operator=(const BinkAudio&) = delete;

	int rate() const { return rate_; }
	int channels() const { return channels_; }
	// A frame's audio packet decoded (`data` followed by at least 8 readable bytes; its first 4 bytes the size of
	// what it decodes to as 16-bit samples): its samples (interleaved, ±1 at full scale) put after those in `out`;
	// false if it isn't right.
	bool decode(const uint8_t* data, size_t size, std::vector<float>& out);

	struct Context;

private:
	int rate_;
	int channels_;
	std::unique_ptr<Context> ctx_;
};

}  // namespace p3::data
