// p3data/bink.hpp without the game's files: a small Bink 1 written bit by bit here (16 × 16, three frames: fill
// blocks, skipped blocks, a raw, a fill and an intra block; one audio block) read back. The game's own Binks are
// checked frame by frame against FFmpeg outside the repository (re/emu/sesion58/bink_check.sh).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "p3data/bink.hpp"

namespace {

#include "p3data/bink_tables.inc"

int failures = 0;

void check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++failures;
	}
}

// Bits as Bink reads them: from the lowest bit of each byte up.
struct BitWriter {
	std::vector<uint8_t> bytes;
	size_t pos = 0;
	void put(uint32_t v, int n) {
		for (int i = 0; i < n; ++i, ++pos) {
			if (pos / 8 >= bytes.size()) {
				bytes.push_back(0);
			}
			if ((v >> i) & 1) {
				bytes[pos / 8] |= uint8_t(1 << (pos % 8));
			}
		}
	}
	void align32() {
		while (pos % 32) {
			put(0, 1);
		}
	}
};

int log2i(unsigned v) {
	int r = 0;
	while (v >>= 1) {
		++r;
	}
	return r;
}

// A plane's bundles' count lengths (the format's, for a plane `width` pixels and `bw` blocks across).
struct Lengths {
	int types, sub, colors, pattern, offs, run;
};

Lengths lengths(int width, int bw) {
	width = (width + 7) & ~7;
	return {log2i(unsigned(width >> 3) + 511) + 1, log2i(unsigned(width >> 4) + 511) + 1,
	        log2i(unsigned(bw * 64) + 511) + 1, log2i(unsigned(bw << 3) + 511) + 1,
	        log2i(unsigned(width >> 3) + 511) + 1, log2i(unsigned(bw * 48) + 511) + 1};
}

// Every tree the plain one (number 0: 4-bit codes): the block types', the sub-block types', the colours' 16 high
// ones and its own, the patterns', the motion's two and the runs'.
void plain_trees(BitWriter& w) {
	for (int i = 0; i < 23; ++i) {
		w.put(0, 4);
	}
}

// A plane of fill blocks of colour `v` (high nibble, low nibble), its bundles otherwise ended.
void fill_plane(BitWriter& w, int width, int bw, int bh, int v) {
	const Lengths l = lengths(width, bw);
	plain_trees(w);
	for (int by = 0; by < bh; ++by) {
		w.put(uint32_t(bw), l.types);  // Block types: bw of them, all the same: 6 (fill).
		w.put(1, 1);
		w.put(6, 4);
		if (by == 0) {
			w.put(0, l.sub);  // The sub-block types ended.
		}
		w.put(uint32_t(bw), l.colors);  // Colours: bw, all the same.
		w.put(1, 1);
		w.put(uint32_t(v >> 4), 4);
		w.put(uint32_t(v & 15), 4);
		if (by == 0) {
			w.put(0, l.pattern);  // The patterns, the motion's x and y, the DCs and the runs ended.
			w.put(0, l.offs);
			w.put(0, l.offs);
			w.put(0, l.offs);
			w.put(0, l.offs);
			w.put(0, l.run);
		}
	}
	w.align32();
}

// A plane of skipped blocks.
void skip_plane(BitWriter& w, int width, int bw, int bh) {
	const Lengths l = lengths(width, bw);
	plain_trees(w);
	for (int by = 0; by < bh; ++by) {
		w.put(uint32_t(bw), l.types);
		w.put(1, 1);
		w.put(0, 4);
		if (by == 0) {
			w.put(0, l.sub);
			w.put(0, l.colors);
			w.put(0, l.pattern);
			w.put(0, l.offs);
			w.put(0, l.offs);
			w.put(0, l.offs);
			w.put(0, l.offs);
			w.put(0, l.run);
		}
	}
	w.align32();
}

void put32(std::vector<uint8_t>& v, uint32_t x) {
	for (int i = 0; i < 4; ++i) {
		v.push_back(uint8_t(x >> (8 * i)));
	}
}

}  // namespace

int main() {
	// The trees taken out of binkplay.exe: each a complete prefix code (its lengths' Kraft sum exactly 1, none longer
	// than the decoder's 7-bit lookup, no code another's start when read from its lowest bit).
	for (int t = 0; t < 16; ++t) {
		int kraft = 0;
		bool prefix_free = true;
		for (int s = 0; s < 16; ++s) {
			const int len = kTreeLengths[t][s];
			check(len >= 1 && len <= 7 && kTreeCodes[t][s] < (1 << len), "a tree's code fits its length");
			kraft += 128 >> len;
			for (int o = 0; o < 16; ++o) {
				const int lo = kTreeLengths[t][o];
				if (o != s && lo <= len && (kTreeCodes[t][s] & ((1 << lo) - 1)) == kTreeCodes[t][o]) {
					prefix_free = false;
				}
			}
		}
		check(kraft == 128, "a tree is complete");
		check(prefix_free, "a tree is a prefix code");
	}

	// Frame 0 (a key frame): Y filled with 100, Cr with 200, Cb with 50 (the planes come Y, Cr, Cb).
	std::vector<std::vector<uint8_t>> video(3);
	{
		BitWriter w;
		w.put(0, 32);
		fill_plane(w, 16, 2, 2, 100);
		fill_plane(w, 8, 1, 1, 200);
		fill_plane(w, 8, 1, 1, 50);
		video[0] = w.bytes;
	}
	// Frame 1: every block skipped (the frame before copied).
	{
		BitWriter w;
		w.put(0, 32);
		skip_plane(w, 16, 2, 2);
		skip_plane(w, 8, 1, 1);
		skip_plane(w, 8, 1, 1);
		video[1] = w.bytes;
	}
	// Frame 2: Y's blocks raw (0..63), fill (7), intra (its DC alone, 808, quantizer 0), skipped; their types read
	// at once by the tree in row 0, and the intra block's DC with them.
	{
		BitWriter w;
		w.put(0, 32);
		const Lengths l = lengths(16, 2);
		plain_trees(w);
		w.put(4, l.types);
		w.put(0, 1);
		for (int t : {9, 6, 5, 0}) {
			w.put(uint32_t(t), 4);
		}
		w.put(0, l.sub);
		w.put(65, l.colors);
		w.put(0, 1);
		for (int i = 0; i < 65; ++i) {
			const int v = i < 64 ? i : 7;
			w.put(uint32_t(v >> 4), 4);
			w.put(uint32_t(v & 15), 4);
		}
		w.put(0, l.pattern);
		w.put(0, l.offs);
		w.put(0, l.offs);
		w.put(1, l.offs);  // One intra DC: 808 in 11 bits.
		w.put(808, 11);
		w.put(0, l.offs);
		w.put(0, l.run);
		w.put(0, l.colors);  // Row 1: only the colours had used all theirs: ended.
		w.put(0, 4);         // The intra block: no coefficient passes, quantizer 0.
		w.put(0, 4);
		w.align32();
		skip_plane(w, 8, 1, 1);
		skip_plane(w, 8, 1, 1);
		video[2] = w.bytes;
	}

	// One audio block at 22,050 Hz mono (1024 coefficients, 23 bands): the DC 2^18 (mantissa 2^22, power 19), the
	// rest zero (two runs of 64 · 8 of width 0): every sample c0 · root / 2 = 2^18 / (32 · 32768) = 0.25.
	std::vector<uint8_t> audio;
	{
		BitWriter w;
		w.put(960 * 2, 32);
		w.put(19, 5);
		w.put(1u << 22, 23);
		w.put(0, 1);
		w.put(0, 5 + 23 + 1);
		for (int i = 0; i < 23; ++i) {
			w.put(0, 8);
		}
		for (int i = 0; i < 2; ++i) {
			w.put(1, 1);
			w.put(15, 4);
			w.put(0, 4);
		}
		w.align32();
		audio = w.bytes;
	}

	std::vector<uint8_t> file = {'B', 'I', 'K', 'i'};
	put32(file, 0);
	put32(file, 3);
	put32(file, 0);
	put32(file, 3);
	put32(file, 16);
	put32(file, 16);
	put32(file, 25);
	put32(file, 1);
	put32(file, 0);
	put32(file, 1);
	put32(file, 960 * 2);
	file.push_back(uint8_t(22050 & 0xFF));
	file.push_back(uint8_t(22050 >> 8));
	file.push_back(0x00);
	file.push_back(0x40);
	put32(file, 7);
	const size_t table = file.size();
	file.resize(file.size() + 16);
	std::vector<uint32_t> offsets;
	for (int f = 0; f < 3; ++f) {
		offsets.push_back(uint32_t(file.size()) | (f == 0 ? 1u : 0u));
		if (f == 0) {
			put32(file, uint32_t(audio.size()));
			file.insert(file.end(), audio.begin(), audio.end());
		} else {
			put32(file, 0);
		}
		file.insert(file.end(), video[size_t(f)].begin(), video[size_t(f)].end());
	}
	offsets.push_back(uint32_t(file.size()));
	for (int i = 0; i < 4; ++i) {
		for (int k = 0; k < 4; ++k) {
			file[table + size_t(4 * i + k)] = uint8_t(offsets[size_t(i)] >> (8 * k));
		}
	}
	const uint32_t size = uint32_t(file.size() - 8);
	for (int k = 0; k < 4; ++k) {
		file[4 + size_t(k)] = uint8_t(size >> (8 * k));
	}
	const char* path = "bink_test.bik";
	std::FILE* o = std::fopen(path, "wb");
	std::fwrite(file.data(), 1, file.size(), o);
	std::fclose(o);

	auto bink = p3::data::BinkFile::open(path);
	check(bink != nullptr, "the file opens");
	if (!bink) {
		return 1;
	}
	check(bink->width() == 16 && bink->height() == 16 && bink->fps_num() == 25 && bink->fps_den() == 1 &&
	          bink->frames() == 3,
	      "its head");
	check(bink->audio_tracks().size() == 1 && bink->audio_tracks()[0].rate == 22050 &&
	          bink->audio_tracks()[0].channels() == 1 && !bink->audio_tracks()[0].dct() && bink->audio_tracks()[0].id == 7,
	      "its audio track");
	check(bink->key_frame(0) && !bink->key_frame(1), "the key frames");

	p3::data::BinkVideo v(16, 16);
	p3::data::BinkAudio a(22050, 1);
	p3::data::BinkFile::Packet packet;
	std::vector<float> samples;
	auto all = [&v](int plane, int value) {
		const int side = plane ? 8 : 16;
		for (int y = 0; y < side; ++y) {
			for (int x = 0; x < side; ++x) {
				if (v.plane(plane)[y * v.stride(plane) + x] != value) {
					return false;
				}
			}
		}
		return true;
	};
	check(bink->read_frame(0, packet) && packet.audio_size[0] == audio.size(), "frame 0 read");
	check(a.decode(packet.data.data() + packet.audio_offset[0], packet.audio_size[0], samples), "its audio decodes");
	check(samples.size() == 960, "one block: 1024 samples less the 64 overlapped");
	bool flat = !samples.empty();
	for (float s : samples) {
		flat = flat && std::fabs(s - 0.25f) < 1e-6f;
	}
	check(flat, "every sample 0.25");
	check(v.decode(packet.data.data() + packet.video_offset, packet.video_size), "frame 0 decodes");
	check(all(0, 100) && all(1, 50) && all(2, 200), "frame 0: the fills (Cr before Cb)");
	check(bink->read_frame(1, packet) && packet.audio_size[0] == 0, "frame 1 read");
	check(v.decode(packet.data.data() + packet.video_offset, packet.video_size), "frame 1 decodes");
	check(all(0, 100) && all(1, 50) && all(2, 200), "frame 1: the frame before, skipped");
	check(bink->read_frame(2, packet), "frame 2 read");
	check(v.decode(packet.data.data() + packet.video_offset, packet.video_size), "frame 2 decodes");
	bool raw = true;
	bool fill = true;
	bool intra = true;
	bool skipped = true;
	for (int y = 0; y < 8; ++y) {
		for (int x = 0; x < 8; ++x) {
			raw = raw && v.plane(0)[y * v.stride(0) + x] == y * 8 + x;
			fill = fill && v.plane(0)[y * v.stride(0) + 8 + x] == 7;
			intra = intra && v.plane(0)[(8 + y) * v.stride(0) + x] == 101;
			skipped = skipped && v.plane(0)[(8 + y) * v.stride(0) + 8 + x] == 100;
		}
	}
	check(raw, "frame 2: the raw block, row by row");
	check(fill, "frame 2: the fill block");
	check(intra, "frame 2: the intra block, its DC alone ((808 · 0x10000 >> 11) + 0x7F) >> 8 = 101");
	check(skipped, "frame 2: the skipped block");
	check(all(1, 50) && all(2, 200), "frame 2: the chroma skipped");
	check(!bink->read_frame(3, packet), "no frame 3");
	std::remove(path);

	if (failures) {
		std::printf("%d failures\n", failures);
		return 1;
	}
	std::printf("bink: all passed\n");
	return 0;
}
