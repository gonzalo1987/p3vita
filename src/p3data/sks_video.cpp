#include "p3data/sks_video.hpp"

#include <cstring>

#include "stb_image.h"

namespace p3::data {

namespace {

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

}  // namespace

std::unique_ptr<SksVideo> SksVideo::open(const std::string& path) {
	std::FILE* f = std::fopen(path.c_str(), "rb");
	if (!f) {
		return nullptr;
	}
	std::unique_ptr<SksVideo> v(new SksVideo());
	v->file_ = f;
	uint8_t head[0x20];
	if (std::fread(head, 1, sizeof(head), f) != sizeof(head) || std::memcmp(head, "SK10", 4) != 0) {
		return nullptr;
	}
	v->width_ = int(le32(head + 4));
	v->height_ = int(le32(head + 8));
	v->fps_ = int(le32(head + 0xC));
	const uint32_t count = le32(head + 0x10);
	if (v->width_ <= 0 || v->height_ <= 0 || v->width_ > 4096 || v->height_ > 4096 || count > 100000) {
		return nullptr;
	}
	std::vector<uint8_t> table(size_t(count) * 8);
	if (!table.empty() && std::fread(table.data(), 1, table.size(), f) != table.size()) {
		return nullptr;
	}
	for (uint32_t i = 0; i < count; ++i) {
		v->table_.emplace_back(le32(&table[size_t(i) * 8]), le32(&table[size_t(i) * 8 + 4]));
	}
	return v;
}

SksVideo::~SksVideo() {
	if (file_) {
		std::fclose(file_);
	}
}

bool SksVideo::frame(int index, std::vector<uint8_t>& rgba) {
	if (index < 0 || index >= frames()) {
		return false;
	}
	const auto [offset, size] = table_[size_t(index)];
	if (size == 0 || size > (16u << 20)) {
		return false;
	}
	jpeg_.resize(size);
	if (std::fseek(file_, long(offset), SEEK_SET) != 0 || std::fread(jpeg_.data(), 1, size, file_) != size) {
		return false;
	}
	int w = 0;
	int h = 0;
	int channels = 0;
	stbi_uc* pixels = stbi_load_from_memory(jpeg_.data(), int(size), &w, &h, &channels, 4);
	if (!pixels) {
		return false;
	}
	const bool fits = w == width_ && h == height_;
	if (fits) {
		rgba.assign(pixels, pixels + size_t(w) * size_t(h) * 4);
	}
	stbi_image_free(pixels);
	return fits;
}

}  // namespace p3::data
