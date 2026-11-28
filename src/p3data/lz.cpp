#include "p3data/lz.hpp"

#include <cstring>

namespace p3::data {

namespace {

// Límite de cordura para la cabecera de un fichero dañado.
constexpr int32_t kMaxFileOutput = 64 * 1024 * 1024;

const char kTruncated[] = "datos LZ truncados";

bool fail(std::string* error, const std::string& message) {
	if (error) {
		*error = message;
	}
	return false;
}

uint32_t read_u32_le(const uint8_t* p) {
	return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

}  // namespace

// With `prefix`, a blob bigger than `capacity` is decoded only up to it.
// (Part 10, the cost on the Vita: the bits taken from a 64-bit word filled four bytes at a time, a literal's flag and
// byte read at once, a match copied by memcpy when it doesn't overlap its source and by memset when it repeats a
// byte; the same bytes and errors as reading bit by bit.)
static bool decompress(const uint8_t* blob, size_t blob_size, uint8_t* out, size_t capacity, size_t& produced,
	std::string* error, bool prefix) {
	produced = 0;
	if (blob_size < 4) {
		return fail(error, "bloque LZ sin cabecera");
	}

	// n == 0: vacío; n < 0: -n bytes almacenados; n > 0: n bytes comprimidos.
	const int32_t n = int32_t(read_u32_le(blob));
	if (n == 0) {
		return true;
	}
	if (n < 0) {
		size_t count = size_t(-int64_t(n));
		if (prefix && count > capacity) {
			count = capacity;
		}
		if (count > blob_size - 4 || count > capacity) {
			return fail(error, "bloque LZ almacenado fuera de límites");
		}
		std::memcpy(out, blob + 4, count);
		produced = count;
		return true;
	}

	const size_t total = size_t(n);
	if (total > capacity && !prefix) {
		return fail(error, "bloque LZ mayor que el búfer de salida");
	}
	const size_t wanted = total < capacity ? total : capacity;
	// Flujo de bits LSB primero: los bytes en orden, cada uno del bit 0 al 7 (las palabras u32 que lee la DLL).
	const uint8_t* p = blob + 4;
	const uint8_t* const end = blob + blob_size;
	uint64_t acc = 0;
	int avail = 0;
	// At least 32 bits when there are (with fewer, the next four bytes; near the end, all that is left): then fewer
	// than a field needs means the stream's end.
	auto fill = [&]() {
		if (avail >= 32) {
			return;
		}
		if (end - p >= 4) {
			acc |= uint64_t(read_u32_le(p)) << avail;
			p += 4;
			avail += 32;
			return;
		}
		while (avail <= 56 && p != end) {
			acc |= uint64_t(*p++) << avail;
			avail += 8;
		}
	};
	auto take = [&](int count) {
		const uint32_t value = uint32_t(acc & ((uint64_t(1) << count) - 1));
		acc >>= count;
		avail -= count;
		return value;
	};
	size_t o = 0;
	while (o < wanted) {
		fill();
		if (avail < 1) {
			return fail(error, kTruncated);
		}
		if (!(acc & 1)) {
			if (avail < 9) {
				return fail(error, kTruncated);
			}
			out[o++] = uint8_t(acc >> 1);
			acc >>= 9;
			avail -= 9;
			continue;
		}
		take(1);

		// Distancia: clase c de 3 bits y c+1 bits extra; va de 1 a 510.
		if (avail < 3) {
			return fail(error, kTruncated);
		}
		const uint32_t distance_class = take(3);
		if (avail < int(distance_class) + 1) {
			return fail(error, kTruncated);
		}
		const uint32_t extra = take(int(distance_class) + 1);
		const size_t distance = extra + (size_t(2) << distance_class) - 1;

		// Longitud: 2 más campos de 2, 3, 4... bits; sigue mientras el campo vale todo unos.
		uint64_t length = 2;
		for (int width = 2;; ++width) {
			if (width > 32) {
				return fail(error, "longitud LZ inválida");
			}
			if (avail < width) {
				fill();
				if (avail < width) {
					return fail(error, "longitud LZ inválida");
				}
			}
			const uint32_t value = take(width);
			length += value;
			if (value != (uint32_t(0xFFFFFFFF) >> (32 - width))) {
				break;
			}
		}

		if (distance > o || length > total - o) {
			return fail(error, "referencia LZ fuera del bloque");
		}
		// Byte a byte: si la distancia es menor que la longitud, repite el patrón.
		const size_t stop = o + size_t(length) < wanted ? o + size_t(length) : wanted;
		const size_t count = stop - o;
		if (distance >= count) {
			std::memcpy(out + o, out + o - distance, count);
		} else if (distance == 1) {
			std::memset(out + o, out[o - 1], count);
		} else {
			for (size_t k = o; k < stop; ++k) {
				out[k] = out[k - distance];
			}
		}
		o = stop;
	}
	produced = wanted;
	return true;
}

bool lz_decompress(const uint8_t* blob, size_t blob_size, uint8_t* out, size_t capacity, size_t& produced,
	std::string* error) {
	return decompress(blob, blob_size, out, capacity, produced, error, false);
}

bool lz_decompress_prefix(const uint8_t* blob, size_t blob_size, uint8_t* out, size_t capacity, size_t& produced) {
	return decompress(blob, blob_size, out, capacity, produced, nullptr, true);
}

bool lz_decompress_file(const uint8_t* data, size_t size, std::vector<uint8_t>& out, std::string* error) {
	if (size < 4) {
		return fail(error, "fichero LZ sin cabecera");
	}
	const int32_t n = int32_t(read_u32_le(data));
	if (n < -kMaxFileOutput || n > kMaxFileOutput) {
		return fail(error, "tamaño LZ declarado inválido");
	}
	out.resize(size_t(n < 0 ? -int64_t(n) : n));
	size_t produced = 0;
	if (!lz_decompress(data, size, out.data(), out.size(), produced, error)) {
		return false;
	}
	if (produced != out.size()) {
		return fail(error, "el fichero LZ no tiene el tamaño declarado");
	}
	return true;
}

}  // namespace p3::data
