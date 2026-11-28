#include "p3data/bink.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace p3::data {

namespace {

#include "bink_tables.inc"

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "the bit reader loads little-endian words");

uint32_t rd32(const uint8_t* p) {
	return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

// Bink's bits: from the lowest bit of each byte up. Past the end it reads zeros (the data must have 8 readable bytes
// after it).
class BitReader {
public:
	BitReader(const uint8_t* data, size_t size) : data_(data), bits_(size * 8) {}
	// The next n bits (n < 32) without taking them.
	uint32_t peek(int n) const {
		if (pos_ > bits_) {
			return 0;
		}
		uint64_t v;
		std::memcpy(&v, data_ + (pos_ >> 3), 8);
		return uint32_t(v >> (pos_ & 7)) & ((1u << n) - 1);
	}
	uint32_t get(int n) {
		const uint32_t v = peek(n);
		pos_ += n;
		return v;
	}
	uint32_t bit() {
		if (pos_ > bits_) {
			return 0;
		}
		const uint32_t v = (data_[pos_ >> 3] >> (pos_ & 7)) & 1;
		++pos_;
		return v;
	}
	void skip(int n) { pos_ += n; }
	void align32() { pos_ = (pos_ + 31) & ~size_t(31); }
	size_t pos() const { return pos_; }
	ptrdiff_t left() const { return ptrdiff_t(bits_) - ptrdiff_t(pos_); }

private:
	const uint8_t* data_;
	size_t bits_;
	size_t pos_ = 0;
};

// The 16 Huffman trees as lookup tables on 7 bits (their longest code): each entry the symbol << 4 | the length.
struct HuffTables {
	uint8_t entry[16][128];
};

HuffTables make_huff_tables() {
	HuffTables t{};
	for (int tree = 0; tree < 16; ++tree) {
		for (int sym = 0; sym < 16; ++sym) {
			const int len = kTreeLengths[tree][sym];
			for (int i = kTreeCodes[tree][sym]; i < 128; i += 1 << len) {
				t.entry[tree][i] = uint8_t(sym << 4 | len);
			}
		}
	}
	return t;
}

const HuffTables kHuff = make_huff_tables();  // (Made as the program starts: no check on each symbol.)

// A bundle's tree: which of the 16 and the order of its symbols.
struct Tree {
	int vlc = 0;
	uint8_t syms[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
};

inline int get_huff(BitReader& br, const Tree& tree) {
	const uint8_t e = kHuff.entry[tree.vlc][br.peek(7)];
	br.skip(e & 15);
	return tree.syms[e >> 4];
}

// Two sorted halves of `size` symbols merged as the bits say (0 the first half's next, 1 the second's).
void merge(BitReader& br, uint8_t* dst, const uint8_t* src, int size) {
	const uint8_t* src2 = src + size;
	int size2 = size;
	do {
		if (!br.bit()) {
			*dst++ = *src++;
			--size;
		} else {
			*dst++ = *src2++;
			--size2;
		}
	} while (size && size2);
	while (size--) {
		*dst++ = *src++;
	}
	while (size2--) {
		*dst++ = *src2++;
	}
}

// A tree read: 4 bits its number (0 the plain 4-bit codes, the symbols in order); then either the first symbols
// listed (1, 3 bits their count less 1, 4 bits each; the others after them in order) or the order shuffled by 1 to 4
// rounds of merges (0, 2 bits the rounds less 1).
bool read_tree(BitReader& br, Tree& tree) {
	if (br.left() < 4) {
		return false;
	}
	for (int i = 0; i < 16; ++i) {
		tree.syms[i] = uint8_t(i);
	}
	tree.vlc = int(br.get(4));
	if (!tree.vlc) {
		return true;
	}
	if (br.bit()) {
		int len = int(br.get(3));
		uint8_t used[16] = {};
		for (int i = 0; i <= len; ++i) {
			tree.syms[i] = uint8_t(br.get(4));
			used[tree.syms[i]] = 1;
		}
		for (int i = 0; i < 16 && len < 15; ++i) {
			if (!used[i]) {
				tree.syms[++len] = uint8_t(i);
			}
		}
	} else {
		const int rounds = int(br.get(2));
		uint8_t a[16];
		uint8_t b[16];
		uint8_t* in = a;
		uint8_t* out = b;
		for (int i = 0; i < 16; ++i) {
			in[i] = uint8_t(i);
		}
		for (int i = 0; i <= rounds; ++i) {
			const int size = 1 << i;
			for (int t = 0; t < 16; t += size << 1) {
				merge(br, out + t, in + t, size);
			}
			std::swap(in, out);
		}
		std::memcpy(tree.syms, in, 16);
	}
	return true;
}

enum Source { kBlockTypes, kSubBlockTypes, kColors, kPattern, kXOff, kYOff, kRun, kByteBundles };
enum BlockType { kSkip, kScaled, kMotion, kRunBlock, kResidue, kIntra, kFill, kInter, kPatternBlock, kRaw };

// A bundle of byte values: those read so far for the plane (`data` up to `dec`; `dec` null once a count of 0 ended
// it) and the next one to use (`ptr`).
struct Bundle {
	int len = 0;  // The bits of each count of values read.
	Tree tree;
	std::vector<uint8_t> data;
	uint8_t* dec = nullptr;
	uint8_t* ptr = nullptr;
	uint8_t* end = nullptr;
};

// The intra or inter blocks' DCs (16-bit values).
struct DcBundle {
	int len = 0;
	std::vector<int16_t> data;
	int16_t* dec = nullptr;
	int16_t* ptr = nullptr;
	int16_t* end = nullptr;
};

int log2i(unsigned v) {
	int r = 0;
	while (v >>= 1) {
		++r;
	}
	return r;
}

// The count of values a bundle reads now: 0 if it still has some to use or has ended; a count of 0 ends it.
template <typename B>
int read_count(BitReader& br, B& b) {
	if (!b.dec || b.dec > b.ptr) {
		return 0;
	}
	const int t = int(br.get(b.len));
	if (!t) {
		b.dec = nullptr;
	}
	return t;
}

// 1: all the same type (4 bits); 0: each by the tree, the symbols 12 to 15 a run of the last one.
bool read_block_types(BitReader& br, Bundle& b) {
	const int t = read_count(br, b);
	if (!t) {
		return true;
	}
	uint8_t* const dec_end = b.dec + t;
	if (dec_end > b.end) {
		return false;
	}
	if (br.bit()) {
		std::memset(b.dec, int(br.get(4)), size_t(t));
		b.dec += t;
		return true;
	}
	int last = 0;
	while (b.dec < dec_end) {
		const int v = get_huff(br, b.tree);
		if (v < 12) {
			last = v;
			*b.dec++ = uint8_t(v);
		} else {
			const int run = kBlockRuns[v - 12];
			if (dec_end - b.dec < run) {
				return false;
			}
			std::memset(b.dec, last, size_t(run));
			b.dec += run;
		}
	}
	return true;
}

// The colours: the high nibble by one of 16 trees chosen by the last high nibble, then the low one.
bool read_colors(BitReader& br, Bundle& b, Tree (&high)[16], int& last_high) {
	const int t = read_count(br, b);
	if (!t) {
		return true;
	}
	uint8_t* const dec_end = b.dec + t;
	if (dec_end > b.end) {
		return false;
	}
	if (br.bit()) {
		last_high = get_huff(br, high[last_high]);
		const int v = last_high << 4 | get_huff(br, b.tree);
		std::memset(b.dec, v, size_t(t));
		b.dec += t;
		return true;
	}
	while (b.dec < dec_end) {
		last_high = get_huff(br, high[last_high]);
		*b.dec++ = uint8_t(last_high << 4 | get_huff(br, b.tree));
	}
	return true;
}

// The two-colour patterns: each byte two symbols, the low nibble first.
bool read_patterns(BitReader& br, Bundle& b) {
	const int t = read_count(br, b);
	if (!t) {
		return true;
	}
	uint8_t* const dec_end = b.dec + t;
	if (dec_end > b.end) {
		return false;
	}
	while (b.dec < dec_end) {
		int v = get_huff(br, b.tree);
		v |= get_huff(br, b.tree) << 4;
		*b.dec++ = uint8_t(v);
	}
	return true;
}

// The motion's offsets: a magnitude then (if not 0) a sign bit.
bool read_motion_values(BitReader& br, Bundle& b) {
	const int t = read_count(br, b);
	if (!t) {
		return true;
	}
	uint8_t* const dec_end = b.dec + t;
	if (dec_end > b.end) {
		return false;
	}
	if (br.bit()) {
		int v = int(br.get(4));
		if (v && br.bit()) {
			v = -v;
		}
		std::memset(b.dec, uint8_t(v), size_t(t));
		b.dec += t;
		return true;
	}
	while (b.dec < dec_end) {
		int v = get_huff(br, b.tree);
		if (v && br.bit()) {
			v = -v;
		}
		*b.dec++ = uint8_t(v);
	}
	return true;
}

// The runs' lengths (less 1).
bool read_runs(BitReader& br, Bundle& b) {
	const int t = read_count(br, b);
	if (!t) {
		return true;
	}
	uint8_t* const dec_end = b.dec + t;
	if (dec_end > b.end) {
		return false;
	}
	if (br.bit()) {
		std::memset(b.dec, int(br.get(4)), size_t(t));
		b.dec += t;
		return true;
	}
	while (b.dec < dec_end) {
		*b.dec++ = uint8_t(get_huff(br, b.tree));
	}
	return true;
}

// The DCs: the first in 11 bits (the inter ones 10 and a sign), then the others in groups of 8 as differences of
// the bits a 4-bit size says (0: the same value), each with a sign if not 0.
bool read_dcs(BitReader& br, DcBundle& b, bool has_sign) {
	int len = read_count(br, b);
	if (!len) {
		return true;
	}
	int v = int(br.get(11 - has_sign));
	if (v && has_sign && br.bit()) {
		v = -v;
	}
	if (b.end - b.dec < 1) {
		return false;
	}
	*b.dec++ = int16_t(v);
	--len;
	for (int i = 0; i < len; i += 8) {
		const int len2 = std::min(len - i, 8);
		if (b.end - b.dec < len2) {
			return false;
		}
		const int bsize = int(br.get(4));
		if (bsize) {
			for (int j = 0; j < len2; ++j) {
				int v2 = int(br.get(bsize));
				if (v2 && br.bit()) {
					v2 = -v2;
				}
				v += v2;
				*b.dec++ = int16_t(v);
				if (v < -32768 || v > 32767) {
					return false;
				}
			}
		} else {
			for (int j = 0; j < len2; ++j) {
				*b.dec++ = int16_t(v);
			}
		}
	}
	return true;
}

// A DCT block's coefficients (the DC already in coef[0]) by position, then its quantizer (4 bits). They come in
// passes from the highest bit count down, over a list of groups split as their bits say (4 at a time, the
// coefficients in kScan's order); a coefficient found is read whole at once (its bits, the top one implied, and a
// sign).
int read_dct_coeffs(BitReader& br, int16_t coef[64]) {
	int coef_list[128];
	int mode_list[128];
	int list_start = 64;
	int list_end = 64;
	coef_list[list_end] = 4;
	mode_list[list_end++] = 0;
	coef_list[list_end] = 24;
	mode_list[list_end++] = 0;
	coef_list[list_end] = 44;
	mode_list[list_end++] = 0;
	coef_list[list_end] = 1;
	mode_list[list_end++] = 3;
	coef_list[list_end] = 2;
	mode_list[list_end++] = 3;
	coef_list[list_end] = 3;
	mode_list[list_end++] = 3;
	auto value = [&br](int bits) {
		if (!bits) {
			return 1 - int(br.bit() << 1);
		}
		int t = int(br.get(bits)) | 1 << bits;
		if (br.bit()) {
			t = -t;
		}
		return t;
	};
	for (int bits = int(br.get(4)) - 1; bits >= 0; --bits) {
		int list_pos = list_start;
		while (list_pos < list_end) {
			if (!(mode_list[list_pos] | coef_list[list_pos]) || !br.bit()) {
				++list_pos;
				continue;
			}
			int ccoef = coef_list[list_pos];
			const int mode = mode_list[list_pos];
			switch (mode) {
			case 0:
			case 2:
				if (mode == 0) {
					coef_list[list_pos] = ccoef + 4;
					mode_list[list_pos] = 1;
				} else {
					coef_list[list_pos] = 0;
					mode_list[list_pos++] = 0;
				}
				for (int i = 0; i < 4; ++i, ++ccoef) {
					if (br.bit()) {
						coef_list[--list_start] = ccoef;
						mode_list[list_start] = 3;
					} else {
						coef[kScan[ccoef]] = int16_t(value(bits));
					}
				}
				break;
			case 1:
				mode_list[list_pos] = 2;
				for (int i = 0; i < 3; ++i) {
					ccoef += 4;
					coef_list[list_end] = ccoef;
					mode_list[list_end++] = 2;
				}
				break;
			case 3:
				coef[kScan[ccoef]] = int16_t(value(bits));
				coef_list[list_pos] = 0;
				mode_list[list_pos++] = 0;
				break;
			}
		}
	}
	return int(br.get(4));
}

// A residue block's differences by position: as the coefficients, in passes over a mask from 1 << (3 bits) down,
// each pass first adding the mask to those found before (a bit each), at most `masks_count` + 1 changes.
void read_residue(BitReader& br, int16_t block[64], int masks_count) {
	int coef_list[128];
	int mode_list[128];
	int nz_coeff[64];
	int nz_count = 0;
	int list_start = 64;
	int list_end = 64;
	coef_list[list_end] = 4;
	mode_list[list_end++] = 0;
	coef_list[list_end] = 24;
	mode_list[list_end++] = 0;
	coef_list[list_end] = 44;
	mode_list[list_end++] = 0;
	coef_list[list_end] = 0;
	mode_list[list_end++] = 2;
	for (int mask = 1 << br.get(3); mask; mask >>= 1) {
		for (int i = 0; i < nz_count; ++i) {
			if (!br.bit()) {
				continue;
			}
			if (block[nz_coeff[i]] < 0) {
				block[nz_coeff[i]] = int16_t(block[nz_coeff[i]] - mask);
			} else {
				block[nz_coeff[i]] = int16_t(block[nz_coeff[i]] + mask);
			}
			if (--masks_count < 0) {
				return;
			}
		}
		int list_pos = list_start;
		while (list_pos < list_end) {
			if (!(coef_list[list_pos] | mode_list[list_pos]) || !br.bit()) {
				++list_pos;
				continue;
			}
			int ccoef = coef_list[list_pos];
			const int mode = mode_list[list_pos];
			switch (mode) {
			case 0:
			case 2:
				if (mode == 0) {
					coef_list[list_pos] = ccoef + 4;
					mode_list[list_pos] = 1;
				} else {
					coef_list[list_pos] = 0;
					mode_list[list_pos++] = 0;
				}
				for (int i = 0; i < 4; ++i, ++ccoef) {
					if (br.bit()) {
						coef_list[--list_start] = ccoef;
						mode_list[list_start] = 3;
					} else {
						nz_coeff[nz_count++] = kScan[ccoef];
						block[kScan[ccoef]] = int16_t(br.bit() ? -mask : mask);
						if (--masks_count < 0) {
							return;
						}
					}
				}
				break;
			case 1:
				mode_list[list_pos] = 2;
				for (int i = 0; i < 3; ++i) {
					ccoef += 4;
					coef_list[list_end] = ccoef;
					mode_list[list_end++] = 2;
				}
				break;
			case 3:
				nz_coeff[nz_count++] = kScan[ccoef];
				block[kScan[ccoef]] = int16_t(br.bit() ? -mask : mask);
				coef_list[list_pos] = 0;
				mode_list[list_pos++] = 0;
				if (--masks_count < 0) {
					return;
				}
				break;
			}
		}
	}
}

// The IDCT of binkplay.exe (0x41D610, 0x41DA30, 0x41DEA0): a column pass on the coefficients dequantized as it goes
// (each times its position's quantizer, >> 11), then a row pass whose sums are rounded by (x + 0x7F) >> 8, the low
// byte kept. Its products by 2896, 2217, 3784 and -5352 (1/√2, …, with 11 bits of fraction), done there by shifts
// and adds, wrap as 32-bit numbers and are shifted down by 11.
constexpr int kA1 = 2896;
constexpr int kA2 = 2217;
constexpr int kA3 = 3784;
constexpr int kA4 = -5352;

inline int mul11(int a, int x) {
	return int32_t(uint32_t(x) * uint32_t(a)) >> 11;
}

inline void transform(const int s[8], int d[8]) {
	const int a0 = s[0] + s[4];
	const int a1 = s[0] - s[4];
	const int a2 = s[2] + s[6];
	const int a3 = mul11(kA1, s[2] - s[6]);
	const int a4 = s[5] + s[3];
	const int a5 = s[5] - s[3];
	const int a6 = s[1] + s[7];
	const int a7 = s[1] - s[7];
	const int b0 = a4 + a6;
	const int b1 = mul11(kA3, a5 + a7);
	const int b2 = mul11(kA4, a5) - b0 + b1;
	const int b3 = mul11(kA1, a6 - a4) - b2;
	const int b4 = mul11(kA2, a7) + b3 - b1;
	d[0] = a0 + a2 + b0;
	d[1] = a1 + a3 - a2 + b2;
	d[2] = a1 - a3 + a2 + b3;
	d[3] = a0 - a2 - b4;
	d[4] = a0 - a2 + b4;
	d[5] = a1 - a3 + a2 - b3;
	d[6] = a1 + a3 - a2 - b2;
	d[7] = a0 + a2 - b0;
}

// The column pass: tmp[row · 8 + column], before the rows' rounding.
void idct_columns(const int16_t coef[64], const uint32_t quant[64], int tmp[64]) {
	for (int i = 0; i < 8; ++i) {
		int s[8];
		for (int k = 0; k < 8; ++k) {
			s[k] = int32_t(uint32_t(int32_t(coef[k * 8 + i])) * quant[k * 8 + i]) >> 11;
		}
		if (!(coef[8 + i] | coef[16 + i] | coef[24 + i] | coef[32 + i] | coef[40 + i] | coef[48 + i] | coef[56 + i])) {
			for (int k = 0; k < 8; ++k) {
				tmp[k * 8 + i] = s[0];
			}
			continue;
		}
		int d[8];
		transform(s, d);
		for (int k = 0; k < 8; ++k) {
			tmp[k * 8 + i] = d[k];
		}
	}
}

// The whole IDCT into out[row · 8 + column] (0..255 each, the low byte kept).
void idct(const int16_t coef[64], const uint32_t quant[64], uint8_t out[64]) {
	int tmp[64];
	idct_columns(coef, quant, tmp);
	for (int r = 0; r < 8; ++r) {
		int d[8];
		transform(tmp + r * 8, d);
		for (int k = 0; k < 8; ++k) {
			out[r * 8 + k] = uint8_t((d[k] + 0x7F) >> 8);
		}
	}
}

// 0x41D610: put.
void idct_put(uint8_t* dst, int stride, const int16_t coef[64], const uint32_t quant[64]) {
	uint8_t out[64];
	idct(coef, quant, out);
	for (int r = 0; r < 8; ++r) {
		std::memcpy(dst + r * stride, out + r * 8, 8);
	}
}

// 0x41DEA0: added to the block (the low byte kept).
void idct_add(uint8_t* dst, int stride, const int16_t coef[64], const uint32_t quant[64]) {
	uint8_t out[64];
	idct(coef, quant, out);
	for (int r = 0; r < 8; ++r) {
		for (int k = 0; k < 8; ++k) {
			dst[r * stride + k] = uint8_t(dst[r * stride + k] + out[r * 8 + k]);
		}
	}
}

// An 8 × 8 block drawn as 16 × 16, each pixel doubled each way (and 0x41DA30's IDCT).
void scale_block(const uint8_t src[64], uint8_t* dst, int stride) {
	for (int r = 0; r < 8; ++r) {
		uint8_t* d0 = dst + 2 * r * stride;
		uint8_t* d1 = d0 + stride;
		for (int k = 0; k < 8; ++k) {
			d0[2 * k] = d0[2 * k + 1] = d1[2 * k] = d1[2 * k + 1] = src[r * 8 + k];
		}
	}
}

void copy_block(uint8_t* dst, const uint8_t* src, int stride) {
	for (int r = 0; r < 8; ++r) {
		std::memcpy(dst + r * stride, src + r * stride, 8);
	}
}

void fill_block(uint8_t* dst, int v, int stride, int size) {
	for (int r = 0; r < size; ++r) {
		std::memset(dst + r * stride, v, size_t(size));
	}
}

}  // namespace

// --- The container --------------------------------------------------------------------------------------------------

BinkFile::~BinkFile() {
	if (file_) {
		std::fclose(file_);
	}
}

std::unique_ptr<BinkFile> BinkFile::open(const std::string& path) {
	std::FILE* f = std::fopen(path.c_str(), "rb");
	if (!f) {
		return nullptr;
	}
	std::unique_ptr<BinkFile> v(new BinkFile());
	v->file_ = f;
	uint8_t head[44];
	if (std::fread(head, 1, sizeof head, f) != sizeof head || std::memcmp(head, "BIK", 3) != 0) {
		return nullptr;
	}
	v->revision_ = head[3];
	const uint32_t frames = rd32(head + 8);
	v->width_ = int(rd32(head + 20));
	v->height_ = int(rd32(head + 24));
	v->fps_num_ = rd32(head + 28);
	v->fps_den_ = rd32(head + 32);
	v->video_flags_ = rd32(head + 36);
	const uint32_t tracks = rd32(head + 40);
	// Revision «i» only, without the alpha plane (0x00100000): every Bink of the game.
	if (v->revision_ != 'i' || (v->video_flags_ & 0x00100000) || frames == 0 || frames > 1000000 || v->width_ <= 0 ||
	    v->width_ > 4096 || v->height_ <= 0 || v->height_ > 4096 || v->fps_num_ == 0 || v->fps_den_ == 0 ||
	    tracks > 256) {
		return nullptr;
	}
	std::vector<uint8_t> t(size_t(tracks) * 12);
	if (!t.empty() && std::fread(t.data(), 1, t.size(), f) != t.size()) {
		return nullptr;
	}
	v->tracks_.resize(tracks);
	for (uint32_t i = 0; i < tracks; ++i) {
		BinkAudioTrack& a = v->tracks_[i];
		a.max_size = rd32(t.data() + 4 * i);
		a.rate = uint16_t(t[4 * tracks + 4 * i] | t[4 * tracks + 4 * i + 1] << 8);
		a.flags = uint16_t(t[4 * tracks + 4 * i + 2] | t[4 * tracks + 4 * i + 3] << 8);
		a.id = rd32(t.data() + 8 * tracks + 4 * i);
	}
	std::vector<uint8_t> o(size_t(frames + 1) * 4);
	if (std::fread(o.data(), 1, o.size(), f) != o.size()) {
		return nullptr;
	}
	v->offsets_.resize(frames + 1);
	for (uint32_t i = 0; i <= frames; ++i) {
		v->offsets_[i] = rd32(o.data() + 4 * i);
	}
	for (uint32_t i = 0; i < frames; ++i) {
		if ((v->offsets_[i + 1] & ~1u) < (v->offsets_[i] & ~1u)) {
			return nullptr;
		}
	}
	return v;
}

bool BinkFile::read_frame(int index, Packet& out) {
	if (index < 0 || index >= frames()) {
		return false;
	}
	const uint32_t from = offsets_[index] & ~1u;
	const uint32_t size = (offsets_[index + 1] & ~1u) - from;
	out.data.assign(size_t(size) + 8, 0);
	if (std::fseek(file_, long(from), SEEK_SET) != 0 || std::fread(out.data.data(), 1, size, file_) != size) {
		return false;
	}
	out.audio_offset.assign(tracks_.size(), 0);
	out.audio_size.assign(tracks_.size(), 0);
	size_t at = 0;
	for (size_t i = 0; i < tracks_.size(); ++i) {
		if (size - at < 4) {
			return false;
		}
		const uint32_t n = rd32(out.data.data() + at);
		at += 4;
		if (n > size - at) {
			return false;
		}
		out.audio_offset[i] = at;
		out.audio_size[i] = n;
		at += n;
	}
	out.video_offset = at;
	out.video_size = size - at;
	return true;
}

// --- The video ------------------------------------------------------------------------------------------------------

struct BinkVideo::Context {
	Bundle bundles[kByteBundles];
	DcBundle intra_dc;
	DcBundle inter_dc;
	Tree col_high[16];
	int col_last = 0;
};

BinkVideo::BinkVideo(int width, int height)
    : width_(width), height_(height), ctx_(new Context()) {
	const int ybw = (width + 7) >> 3;
	const int ybh = (height + 7) >> 3;
	const int cbw = (width + 15) >> 4;
	const int cbh = (height + 15) >> 4;
	ystride_ = ybw * 8;
	cstride_ = cbw * 8;
	for (auto& frame : planes_) {
		frame[0].assign(size_t(ystride_) * ybh * 8, 0);
		frame[1].assign(size_t(cstride_) * cbh * 8, 0);
		frame[2].assign(size_t(cstride_) * cbh * 8, 0);
	}
	// Each bundle holds 64 values a block of the largest plane, and a row of blocks' worth more (what a row can use
	// past what was read, in a broken frame).
	const size_t blocks = size_t(ybw) * ybh;
	const size_t room = blocks * 64;
	const size_t slack = size_t(ybw) * 64 + 64;
	for (Bundle& b : ctx_->bundles) {
		b.data.assign(room + slack, 0);
	}
	for (DcBundle* b : {&ctx_->intra_dc, &ctx_->inter_dc}) {
		b->data.assign(room / 2 + slack, 0);
	}
}

BinkVideo::~BinkVideo() = default;

namespace {

// The lengths of the bundles' counts for a plane of `width` pixels and `bw` blocks across.
void init_lengths(BinkVideo::Context& c, int width, int bw) {
	width = (width + 7) & ~7;
	c.bundles[kBlockTypes].len = log2i(unsigned(width >> 3) + 511) + 1;
	c.bundles[kSubBlockTypes].len = log2i(unsigned(width >> 4) + 511) + 1;
	c.bundles[kColors].len = log2i(unsigned(bw * 64) + 511) + 1;
	const int dc_len = log2i(unsigned(width >> 3) + 511) + 1;
	c.intra_dc.len = c.inter_dc.len = c.bundles[kXOff].len = c.bundles[kYOff].len = dc_len;
	c.bundles[kPattern].len = log2i(unsigned(bw << 3) + 511) + 1;
	c.bundles[kRun].len = log2i(unsigned(bw * 48) + 511) + 1;
}

// A plane decoded into `dst` (the frame before in `prev`; both `stride` bytes a row, `bw` × `bh` blocks).
bool decode_plane(BitReader& br, BinkVideo::Context& c, uint8_t* const dst_base, const uint8_t* const prev_base,
                  int stride, int bw, int bh, int width) {
	init_lengths(c, std::max(width, 8), bw);
	// The bundles in the order of Source with the DCs after the motion's: the trees of all but the DCs, the colours'
	// 16 high trees before its own.
	static const int order[9] = {kBlockTypes, kSubBlockTypes, kColors, kPattern, kXOff, kYOff, -1, -2, kRun};
	for (int n : order) {
		if (n == -1 || n == -2) {
			DcBundle& d = n == -1 ? c.intra_dc : c.inter_dc;
			d.dec = d.ptr = d.data.data();
			d.end = d.data.data() + (d.data.size() - size_t(bw) * 64 - 64);
			continue;
		}
		Bundle& b = c.bundles[n];
		if (n == kColors) {
			for (Tree& t : c.col_high) {
				if (!read_tree(br, t)) {
					return false;
				}
			}
			c.col_last = 0;
		}
		if (!read_tree(br, b.tree)) {
			return false;
		}
		b.dec = b.ptr = b.data.data();
		b.end = b.data.data() + (b.data.size() - size_t(bw) * 64 - 64);
	}
	Bundle* const B = c.bundles;
	auto value = [B](int n) -> int { return *B[n].ptr++; };
	auto offset = [B](int n) -> int { return int8_t(*B[n].ptr++); };
	int coordmap[64];
	for (int i = 0; i < 64; ++i) {
		coordmap[i] = (i & 7) + (i >> 3) * stride;
	}
	const ptrdiff_t ref_end = (ptrdiff_t(bw) - 1 + ptrdiff_t(stride) * (bh - 1)) * 8;
	uint8_t ublock[64];
	int16_t coef[64];

	for (int by = 0; by < bh; ++by) {
		if (!read_block_types(br, B[kBlockTypes]) || !read_block_types(br, B[kSubBlockTypes]) ||
		    !read_colors(br, B[kColors], c.col_high, c.col_last) || !read_patterns(br, B[kPattern]) ||
		    !read_motion_values(br, B[kXOff]) || !read_motion_values(br, B[kYOff]) ||
		    !read_dcs(br, c.intra_dc, false) || !read_dcs(br, c.inter_dc, true) || !read_runs(br, B[kRun])) {
			return false;
		}
		const ptrdiff_t row = ptrdiff_t(8) * by * stride;
		for (int bx = 0; bx < bw; ++bx) {
			const ptrdiff_t at = row + 8 * bx;
			uint8_t* const dst = dst_base + at;
			const uint8_t* const prev = prev_base + at;
			int blk = value(kBlockTypes);
			// A 16 × 16 block's type on its second row (or second column) stands for the block already drawn.
			if (((by & 1) || (bx & 1)) && blk == kScaled) {
				++bx;
				continue;
			}
			auto moved = [&](const uint8_t*& ref) {
				const int xoff = offset(kXOff);
				const int yoff = offset(kYOff);
				const ptrdiff_t r = at + xoff + ptrdiff_t(yoff) * stride;
				if (r < 0 || r > ref_end) {
					return false;
				}
				ref = prev_base + r;
				return true;
			};
			auto run_fill = [&](uint8_t* out, const int* map) {
				const uint8_t* scan = kPatterns[br.get(4)];
				int i = 0;
				do {
					const int run = value(kRun) + 1;
					i += run;
					if (i > 64) {
						return false;
					}
					if (br.bit()) {
						const int v = value(kColors);
						for (int j = 0; j < run; ++j) {
							out[map ? map[*scan++] : *scan++] = uint8_t(v);
						}
					} else {
						for (int j = 0; j < run; ++j) {
							out[map ? map[*scan++] : *scan++] = uint8_t(value(kColors));
						}
					}
				} while (i < 63);
				if (i == 63) {
					out[map ? map[*scan] : *scan] = uint8_t(value(kColors));
				}
				return true;
			};
			const uint8_t* ref = nullptr;
			switch (blk) {
			case kSkip:
				copy_block(dst, prev, stride);
				break;
			case kScaled: {
				blk = value(kSubBlockTypes);
				switch (blk) {
				case kRunBlock:
					if (!run_fill(ublock, nullptr)) {
						return false;
					}
					break;
				case kIntra:
					std::memset(coef, 0, sizeof coef);
					coef[0] = *c.intra_dc.ptr++;
					idct(coef, kIntraQuant[read_dct_coeffs(br, coef)], ublock);
					break;
				case kFill:
					fill_block(dst, value(kColors), stride, 16);
					break;
				case kPatternBlock: {
					int col[2];
					col[0] = value(kColors);
					col[1] = value(kColors);
					for (int j = 0; j < 8; ++j) {
						int v = value(kPattern);
						for (int i = 0; i < 8; ++i, v >>= 1) {
							ublock[i + j * 8] = uint8_t(col[v & 1]);
						}
					}
					break;
				}
				case kRaw:
					for (int i = 0; i < 64; ++i) {
						ublock[i] = uint8_t(value(kColors));
					}
					break;
				default:
					return false;
				}
				if (blk != kFill) {
					scale_block(ublock, dst, stride);
				}
				++bx;
				break;
			}
			case kMotion:
				if (!moved(ref)) {
					return false;
				}
				copy_block(dst, ref, stride);
				break;
			case kRunBlock:
				if (!run_fill(dst, coordmap)) {
					return false;
				}
				break;
			case kResidue: {
				if (!moved(ref)) {
					return false;
				}
				copy_block(dst, ref, stride);
				std::memset(coef, 0, sizeof coef);
				read_residue(br, coef, int(br.get(7)));
				for (int r = 0; r < 8; ++r) {
					for (int k = 0; k < 8; ++k) {
						dst[r * stride + k] = uint8_t(dst[r * stride + k] + coef[r * 8 + k]);
					}
				}
				break;
			}
			case kIntra:
				std::memset(coef, 0, sizeof coef);
				coef[0] = *c.intra_dc.ptr++;
				idct_put(dst, stride, coef, kIntraQuant[read_dct_coeffs(br, coef)]);
				break;
			case kFill:
				fill_block(dst, value(kColors), stride, 8);
				break;
			case kInter:
				if (!moved(ref)) {
					return false;
				}
				copy_block(dst, ref, stride);
				std::memset(coef, 0, sizeof coef);
				coef[0] = *c.inter_dc.ptr++;
				idct_add(dst, stride, coef, kInterQuant[read_dct_coeffs(br, coef)]);
				break;
			case kPatternBlock: {
				int col[2];
				col[0] = value(kColors);
				col[1] = value(kColors);
				for (int i = 0; i < 8; ++i) {
					int v = value(kPattern);
					for (int j = 0; j < 8; ++j, v >>= 1) {
						dst[i * stride + j] = uint8_t(col[v & 1]);
					}
				}
				break;
			}
			case kRaw:
				for (int i = 0; i < 8; ++i) {
					std::memcpy(dst + i * stride, B[kColors].ptr + i * 8, 8);
				}
				B[kColors].ptr += 64;
				break;
			default:
				return false;
			}
		}
		// A broken frame may use more values than it read: never past a bundle's room.
		for (int n = 0; n < kByteBundles; ++n) {
			if (B[n].ptr > B[n].end) {
				return false;
			}
		}
		if (c.intra_dc.ptr > c.intra_dc.end || c.inter_dc.ptr > c.inter_dc.end) {
			return false;
		}
	}
	br.align32();
	return true;
}

}  // namespace

bool BinkVideo::decode(const uint8_t* data, size_t size) {
	if (size < 4) {
		return true;  // No picture: the last one stays.
	}
	const int prev = cur_;
	cur_ ^= 1;
	BitReader br(data, size);
	br.skip(32);
	// The planes come as Y, Cr, Cb (revisions «h» and later swap the two).
	static const int planes[3] = {0, 2, 1};
	for (int k = 0; k < 3; ++k) {
		const int p = planes[k];
		const bool chroma = p != 0;
		const int bw = chroma ? (width_ + 15) >> 4 : (width_ + 7) >> 3;
		const int bh = chroma ? (height_ + 15) >> 4 : (height_ + 7) >> 3;
		if (!decode_plane(br, *ctx_, planes_[cur_][p].data(), planes_[prev][p].data(), stride(p), bw, bh,
		                  width_ >> int(chroma))) {
			return false;
		}
		if (br.pos() >= size * 8) {
			break;
		}
	}
	return true;
}

// --- The audio ------------------------------------------------------------------------------------------------------

struct BinkAudio::Context {
	int frame_len = 0;
	int overlap_len = 0;
	int block_size = 0;
	int num_bands = 0;
	int bands[26] = {};
	float root = 0;
	float quant_table[96] = {};
	bool first = true;
	std::vector<float> coeffs;
	std::vector<float> previous;
	// The inverse real DFT through a complex FFT of half its size.
	int half = 0;
	std::vector<float> work;     // half complex values
	std::vector<int> bitrev;     // half
	std::vector<float> fft_cos;  // half / 2
	std::vector<float> fft_sin;
	std::vector<float> post_cos;  // half
	std::vector<float> post_sin;

	void inverse_rdft(float* c);
	bool decode_block(BitReader& br, std::vector<float>& out);
};

BinkAudio::BinkAudio(int rate, int channels) : rate_(rate), channels_(channels), ctx_(new Context()) {
	Context& c = *ctx_;
	int frame_len_bits = rate < 22050 ? 9 : rate < 44100 ? 10 : 11;
	// The channels go interleaved through one transform: as one channel at their rates together.
	const int sample_rate = rate * channels;
	frame_len_bits += log2i(unsigned(std::max(channels, 1)));
	c.frame_len = 1 << frame_len_bits;
	c.overlap_len = c.frame_len / 16;
	c.block_size = c.frame_len - c.overlap_len;
	const int sample_rate_half = (sample_rate + 1) / 2;
	c.root = float(2.0 / (std::sqrt(double(c.frame_len)) * 32768.0));
	for (int i = 0; i < 96; ++i) {
		c.quant_table[i] = float(std::pow(10.0, 0.066399999 * i)) * c.root;
	}
	for (c.num_bands = 1; c.num_bands < 25; ++c.num_bands) {
		if (unsigned(sample_rate_half) <= kCriticalFreqs[c.num_bands - 1]) {
			break;
		}
	}
	c.bands[0] = 2;
	for (int i = 1; i < c.num_bands; ++i) {
		c.bands[i] = int(kCriticalFreqs[i - 1] * unsigned(c.frame_len) / unsigned(sample_rate_half)) & ~1;
	}
	c.bands[c.num_bands] = c.frame_len;
	c.coeffs.assign(size_t(c.frame_len) + 2, 0.f);
	c.previous.assign(size_t(c.overlap_len), 0.f);

	c.half = c.frame_len / 2;
	c.work.assign(size_t(c.half) * 2, 0.f);
	c.bitrev.resize(size_t(c.half));
	const int hbits = frame_len_bits - 1;
	for (int i = 0; i < c.half; ++i) {
		int r = 0;
		for (int b = 0; b < hbits; ++b) {
			r |= ((i >> b) & 1) << (hbits - 1 - b);
		}
		c.bitrev[size_t(i)] = r;
	}
	const double pi = 3.14159265358979323846;
	c.fft_cos.resize(size_t(c.half / 2));
	c.fft_sin.resize(size_t(c.half / 2));
	for (int j = 0; j < c.half / 2; ++j) {
		c.fft_cos[size_t(j)] = float(std::cos(2 * pi * j / c.half));
		c.fft_sin[size_t(j)] = float(std::sin(2 * pi * j / c.half));
	}
	c.post_cos.resize(size_t(c.half));
	c.post_sin.resize(size_t(c.half));
	for (int k = 0; k < c.half; ++k) {
		c.post_cos[size_t(k)] = float(std::cos(2 * pi * k / c.frame_len));
		c.post_sin[size_t(k)] = float(std::sin(2 * pi * k / c.frame_len));
	}
}

BinkAudio::~BinkAudio() = default;

// The block's samples from its coefficients (c[0] the DC, c[1] the highest frequency's, then each other frequency's
// two parts): x[n] = c0 / 2 + (−1)^n · c1 / 2 + Σ (re_k · cos(2πkn/N) + im_k · sin(2πkn/N)), in place.
void BinkAudio::Context::inverse_rdft(float* c) {
	const int h = half;
	float* w = work.data();
	// The spectrum Y_k = re_k − i·im_k folded into a complex sequence of half the length, whose inverse FFT gives the
	// even samples as its real parts and the odd ones as its imaginary parts.
	for (int k = 0; k < h; ++k) {
		const float yr = k ? c[2 * k] : c[0];
		const float yi = k ? -c[2 * k + 1] : 0.f;
		const int m = h - k;
		const float mr = m < h ? c[2 * m] : c[1];
		const float mi = m < h ? c[2 * m + 1] : 0.f;  // conj(Y_m) = re_m + i·im_m
		const float ar = yr + mr;
		const float ai = yi + mi;
		const float dr = yr - mr;
		const float di = yi - mi;
		const float br = dr * post_cos[size_t(k)] - di * post_sin[size_t(k)];
		const float bi = dr * post_sin[size_t(k)] + di * post_cos[size_t(k)];
		const int j = bitrev[size_t(k)];
		w[2 * j] = ar - bi;
		w[2 * j + 1] = ai + br;
	}
	for (int len = 2; len <= h; len <<= 1) {
		const int step = h / len;
		for (int i = 0; i < h; i += len) {
			for (int j = 0; j < len / 2; ++j) {
				const float cr = fft_cos[size_t(j * step)];
				const float ci = fft_sin[size_t(j * step)];
				float* p = w + 2 * (i + j);
				float* q = w + 2 * (i + j + len / 2);
				const float tr = q[0] * cr - q[1] * ci;
				const float ti = q[0] * ci + q[1] * cr;
				q[0] = p[0] - tr;
				q[1] = p[1] - ti;
				p[0] += tr;
				p[1] += ti;
			}
		}
	}
	for (int m = 0; m < h; ++m) {
		c[2 * m] = w[2 * m] * 0.5f;
		c[2 * m + 1] = w[2 * m + 1] * 0.5f;
	}
}

namespace {

// A float of the audio: 5 bits a power of two, 23 bits the mantissa, a sign bit.
float get_float(BitReader& br) {
	const int power = int(br.get(5));
	float f = std::ldexp(float(br.get(23)), power - 23);
	if (br.bit()) {
		f = -f;
	}
	return f;
}

}  // namespace

// A block: the first two coefficients as floats, a quantizer for each band (8 bits), then the others in runs of 8
// (or of kAudioRuns[4 bits] · 8 after a 1), each run with the bits of its values (4 bits; 0 all zero) and a sign
// after each value not 0.
bool BinkAudio::Context::decode_block(BitReader& br, std::vector<float>& out) {
	float* c = coeffs.data();
	if (br.left() < 58) {
		return false;
	}
	c[0] = get_float(br) * root;
	c[1] = get_float(br) * root;
	if (br.left() < num_bands * 8) {
		return false;
	}
	float quant[25];
	for (int i = 0; i < num_bands; ++i) {
		quant[i] = quant_table[std::min(int(br.get(8)), 95)];
	}
	int k = 0;
	float q = quant[0];
	int i = 2;
	while (i < frame_len) {
		int j = br.bit() ? i + kAudioRuns[br.get(4)] * 8 : i + 8;
		j = std::min(j, frame_len);
		const int width = int(br.get(4));
		if (width == 0) {
			std::fill(c + i, c + j, 0.f);
			i = j;
			while (bands[k] < i) {
				q = quant[k++];
			}
		} else {
			while (i < j) {
				if (bands[k] == i) {
					q = quant[k++];
				}
				const int coeff = int(br.get(width));
				if (coeff) {
					c[i] = br.bit() ? -q * float(coeff) : q * float(coeff);
				} else {
					c[i] = 0.f;
				}
				++i;
			}
		}
	}
	inverse_rdft(c);
	if (!first) {
		const int count = overlap_len;
		for (int n = 0; n < overlap_len; ++n) {
			c[n] = (previous[size_t(n)] * float(count - n) + c[n] * float(n)) / float(count);
		}
	}
	std::copy(c + frame_len - overlap_len, c + frame_len, previous.begin());
	first = false;
	out.insert(out.end(), c, c + block_size);
	return true;
}

bool BinkAudio::decode(const uint8_t* data, size_t size, std::vector<float>& out) {
	if (size < 4) {
		return false;
	}
	BitReader br(data, size);
	br.skip(32);  // The size it decodes to.
	while (br.left() > 0) {
		if (!ctx_->decode_block(br, out)) {
			return false;
		}
		br.align32();
	}
	return true;
}

}  // namespace p3::data
