#include "arena_motion.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace arena31::motion {
namespace {

[[noreturn]] void fail(const std::string& message) {
    throw std::runtime_error(message);
}

void check(bool condition, const std::string& message) {
    if (!condition)
        fail(message);
}

uint32_t read_be32(const std::vector<uint8_t>& b, size_t pos) {
    if (pos + 4 > b.size())
        fail("lectura fuera de rango");
    return (static_cast<uint32_t>(b[pos]) << 24) |
           (static_cast<uint32_t>(b[pos + 1]) << 16) |
           (static_cast<uint32_t>(b[pos + 2]) << 8) |
           static_cast<uint32_t>(b[pos + 3]);
}

uint32_t read_le32(const std::vector<uint8_t>& b, size_t pos) {
    if (pos + 4 > b.size())
        fail("lectura fuera de rango");
    return static_cast<uint32_t>(b[pos]) |
           (static_cast<uint32_t>(b[pos + 1]) << 8) |
           (static_cast<uint32_t>(b[pos + 2]) << 16) |
           (static_cast<uint32_t>(b[pos + 3]) << 24);
}

uint16_t read_be16(const std::vector<uint8_t>& b, size_t pos) {
    if (pos + 2 > b.size())
        fail("lectura fuera de rango");
    return static_cast<uint16_t>((static_cast<uint16_t>(b[pos]) << 8) |
                                 static_cast<uint16_t>(b[pos + 1]));
}

float read_f32be(const std::vector<uint8_t>& b, size_t pos) {
    const uint32_t raw = read_be32(b, pos);
    float value;
    std::memcpy(&value, &raw, sizeof(value));
    return value;
}

int16_t read_i16be(const std::vector<uint8_t>& b, size_t pos) {
    return static_cast<int16_t>(read_be16(b, pos));
}

void write_be32(std::vector<uint8_t>& b, size_t pos, uint32_t v) {
    if (pos + 4 > b.size())
        fail("escritura fuera de rango");
    b[pos] = static_cast<uint8_t>(v >> 24);
    b[pos + 1] = static_cast<uint8_t>(v >> 16);
    b[pos + 2] = static_cast<uint8_t>(v >> 8);
    b[pos + 3] = static_cast<uint8_t>(v);
}

void write_f32be(std::vector<uint8_t>& b, size_t pos, double value) {
    const float f = static_cast<float>(value);
    uint32_t raw;
    std::memcpy(&raw, &f, sizeof(raw));
    write_be32(b, pos, raw);
}

void write_i16be(std::vector<uint8_t>& b, size_t pos, int value) {
    if (pos + 2 > b.size())
        fail("escritura fuera de rango");
    check(value >= -32768 && value <= 32767, "valor de curva fuera de rango");
    const uint16_t raw = static_cast<uint16_t>(static_cast<int16_t>(value));
    b[pos] = static_cast<uint8_t>(raw >> 8);
    b[pos + 1] = static_cast<uint8_t>(raw);
}

int round_py(double value) {
    return static_cast<int>(std::nearbyint(value));
}

double round_dec(double value, double scale) {
    return std::nearbyint(value * scale) / scale;
}

class Sha256 {
public:
    void update(const uint8_t* data, size_t len) {
        total_ += len;
        while (len) {
            const size_t take = std::min(len, sizeof(buffer_) - buffer_len_);
            std::memcpy(buffer_ + buffer_len_, data, take);
            buffer_len_ += take;
            data += take;
            len -= take;
            if (buffer_len_ == 64) {
                process(buffer_);
                buffer_len_ = 0;
            }
        }
    }

    std::array<uint8_t, 32> finish() {
        const uint64_t bits = total_ * 8u;
        buffer_[buffer_len_++] = 0x80;
        if (buffer_len_ > 56) {
            while (buffer_len_ < 64)
                buffer_[buffer_len_++] = 0;
            process(buffer_);
            buffer_len_ = 0;
        }
        while (buffer_len_ < 56)
            buffer_[buffer_len_++] = 0;
        for (int i = 7; i >= 0; --i)
            buffer_[buffer_len_++] = static_cast<uint8_t>(bits >> (i * 8));
        process(buffer_);
        std::array<uint8_t, 32> out{};
        for (int i = 0; i < 8; ++i) {
            out[static_cast<size_t>(i * 4)] = static_cast<uint8_t>(h_[i] >> 24);
            out[static_cast<size_t>(i * 4 + 1)] = static_cast<uint8_t>(h_[i] >> 16);
            out[static_cast<size_t>(i * 4 + 2)] = static_cast<uint8_t>(h_[i] >> 8);
            out[static_cast<size_t>(i * 4 + 3)] = static_cast<uint8_t>(h_[i]);
        }
        return out;
    }

private:
    static uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void process(const uint8_t* block) {
        static constexpr uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
            0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
            0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
            0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
            0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
            0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
            0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
            0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
            0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
        };
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
                   (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(block[i * 4 + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
        uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ (~e & g);
            const uint32_t t1 = h + s1 + ch + k[i] + w[i];
            const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t t2 = s0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
        h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
    }

    uint32_t h_[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    uint64_t total_ = 0;
    uint8_t buffer_[64]{};
    size_t buffer_len_ = 0;
};

std::string sha256_hex(const std::vector<uint8_t>& data) {
    Sha256 hash;
    if (!data.empty())
        hash.update(data.data(), data.size());
    const auto digest = hash.finish();
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (uint8_t byte : digest) {
        out.push_back(digits[byte >> 4]);
        out.push_back(digits[byte & 0x0Fu]);
    }
    return out;
}

std::string lower_ascii(std::string s) {
    for (char& c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

struct BitReader {
    const uint8_t* data;
    size_t size;
    size_t pos = 0;
    unsigned bit = 0;

    bool read_bits(int n, unsigned& out) {
        unsigned value = 0;
        for (int i = 0; i < n; ++i) {
            if (pos >= size)
                return false;
            value |= (static_cast<unsigned>(data[pos] >> bit) & 1u) << i;
            if (++bit == 8) {
                bit = 0;
                ++pos;
            }
        }
        out = value;
        return true;
    }

    bool align_byte() {
        if (bit) {
            bit = 0;
            ++pos;
        }
        return pos <= size;
    }
};

struct Huffman {
    int count[16]{};
    int symbol[288]{};
};

void build_huffman(Huffman& h, const std::vector<int>& lengths) {
    std::memset(h.count, 0, sizeof(h.count));
    for (int length : lengths) {
        check(length >= 0 && length <= 15, "longitud Huffman invalida");
        ++h.count[length];
    }
    int offsets[16]{};
    for (int len = 1; len < 15; ++len)
        offsets[len + 1] = offsets[len] + h.count[len];
    for (size_t sym = 0; sym < lengths.size(); ++sym) {
        const int len = lengths[sym];
        if (len)
            h.symbol[offsets[len]++] = static_cast<int>(sym);
    }
}

bool decode_symbol(BitReader& br, const Huffman& h, int& symbol) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
        unsigned bit;
        if (!br.read_bits(1, bit))
            return false;
        code |= static_cast<int>(bit);
        const int count = h.count[len];
        if (code - count < first) {
            symbol = h.symbol[index + (code - first)];
            return true;
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return false;
}

bool inflate_raw(const uint8_t* input, size_t input_size, size_t expected,
                 std::vector<uint8_t>& output) {
    static constexpr int kLengthBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258,
    };
    static constexpr int kLengthExtra[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
    };
    static constexpr int kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
    };
    static constexpr int kDistExtra[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13,
    };
    static constexpr int kOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
    };
    BitReader br{input, input_size};
    output.clear();
    if (expected)
        output.reserve(expected);
    bool final = false;
    while (!final) {
        unsigned bfinal = 0, btype = 0;
        if (!br.read_bits(1, bfinal) || !br.read_bits(2, btype))
            return false;
        final = bfinal != 0;
        if (btype == 0) {
            if (!br.align_byte() || br.pos + 4 > br.size)
                return false;
            const unsigned len = unsigned(input[br.pos]) | (unsigned(input[br.pos + 1]) << 8);
            const unsigned nlen = unsigned(input[br.pos + 2]) | (unsigned(input[br.pos + 3]) << 8);
            br.pos += 4;
            if ((len ^ 0xFFFFu) != nlen || br.pos + len > br.size)
                return false;
            output.insert(output.end(), input + br.pos, input + br.pos + len);
            br.pos += len;
            continue;
        }
        if (btype != 1 && btype != 2)
            return false;
        Huffman lit{}, dist{};
        if (btype == 1) {
            std::vector<int> lit_lengths(288, 8);
            for (int i = 144; i <= 255; ++i)
                lit_lengths[static_cast<size_t>(i)] = 9;
            for (int i = 256; i <= 279; ++i)
                lit_lengths[static_cast<size_t>(i)] = 7;
            for (int i = 280; i <= 287; ++i)
                lit_lengths[static_cast<size_t>(i)] = 8;
            std::vector<int> dist_lengths(32, 5);
            build_huffman(lit, lit_lengths);
            build_huffman(dist, dist_lengths);
        } else {
            unsigned hlit = 0, hdist = 0, hclen = 0;
            if (!br.read_bits(5, hlit) || !br.read_bits(5, hdist) || !br.read_bits(4, hclen))
                return false;
            hlit += 257;
            hdist += 1;
            hclen += 4;
            if (hlit > 286 || hdist > 30)
                return false;
            std::vector<int> code_lengths(19, 0);
            for (unsigned i = 0; i < hclen; ++i) {
                unsigned v = 0;
                if (!br.read_bits(3, v))
                    return false;
                code_lengths[static_cast<size_t>(kOrder[i])] = static_cast<int>(v);
            }
            Huffman code_huff;
            build_huffman(code_huff, code_lengths);
            std::vector<int> lengths(hlit + hdist, 0);
            size_t n = 0;
            while (n < lengths.size()) {
                int symbol = 0;
                if (!decode_symbol(br, code_huff, symbol))
                    return false;
                if (symbol <= 15) {
                    lengths[n++] = symbol;
                } else if (symbol == 16) {
                    unsigned extra = 0;
                    if (n == 0 || !br.read_bits(2, extra))
                        return false;
                    const size_t repeat = 3u + extra;
                    if (n + repeat > lengths.size())
                        return false;
                    const int previous = lengths[n - 1];
                    for (size_t i = 0; i < repeat; ++i)
                        lengths[n++] = previous;
                } else if (symbol == 17) {
                    unsigned extra = 0;
                    if (!br.read_bits(3, extra))
                        return false;
                    const size_t repeat = 3u + extra;
                    if (n + repeat > lengths.size())
                        return false;
                    for (size_t i = 0; i < repeat; ++i)
                        lengths[n++] = 0;
                } else if (symbol == 18) {
                    unsigned extra = 0;
                    if (!br.read_bits(7, extra))
                        return false;
                    const size_t repeat = 11u + extra;
                    if (n + repeat > lengths.size())
                        return false;
                    for (size_t i = 0; i < repeat; ++i)
                        lengths[n++] = 0;
                } else {
                    return false;
                }
            }
            std::vector<int> lit_lengths(lengths.begin(), lengths.begin() + hlit);
            std::vector<int> dist_lengths(lengths.begin() + hlit, lengths.end());
            build_huffman(lit, lit_lengths);
            build_huffman(dist, dist_lengths);
        }
        for (;;) {
            int symbol = 0;
            if (!decode_symbol(br, lit, symbol))
                return false;
            if (symbol < 256) {
                output.push_back(static_cast<uint8_t>(symbol));
            } else if (symbol == 256) {
                break;
            } else {
                const int li = symbol - 257;
                if (li < 0 || li >= 29)
                    return false;
                unsigned length = static_cast<unsigned>(kLengthBase[li]);
                if (kLengthExtra[li]) {
                    unsigned extra = 0;
                    if (!br.read_bits(kLengthExtra[li], extra))
                        return false;
                    length += extra;
                }
                int dsym = 0;
                if (!decode_symbol(br, dist, dsym) || dsym < 0 || dsym >= 30)
                    return false;
                unsigned distance = static_cast<unsigned>(kDistBase[dsym]);
                if (kDistExtra[dsym]) {
                    unsigned extra = 0;
                    if (!br.read_bits(kDistExtra[dsym], extra))
                        return false;
                    distance += extra;
                }
                if (distance == 0 || distance > output.size())
                    return false;
                for (unsigned i = 0; i < length; ++i)
                    output.push_back(output[output.size() - distance]);
            }
            if (expected && output.size() > expected)
                return false;
        }
    }
    if (expected && output.size() != expected)
        return false;
    return true;
}

std::vector<uint8_t> pack_segs_uncompressed(const std::vector<uint8_t>& raw) {
    const size_t count = (raw.size() + 65535u) / 65536u;
    check(count > 0 && count <= 0xFFFFu, "SEGS demasiado grande");
    const size_t header = (16u + 8u * count + 15u) & ~size_t(15u);
    std::vector<uint8_t> out(header, 0);
    size_t cursor = header;
    for (size_t i = 0; i < count; ++i) {
        const size_t begin = i * 65536u;
        const size_t end = std::min(raw.size(), begin + 65536u);
        const size_t chunk_size = end - begin;
        // Descriptor is big-endian u16 comp, u16 raw, u32 offset.
        const uint16_t cw = static_cast<uint16_t>(chunk_size % 65536u);
        const uint16_t rw = static_cast<uint16_t>(chunk_size % 65536u);
        const uint32_t off = static_cast<uint32_t>(cursor);
        out[16u + i * 8u + 0] = static_cast<uint8_t>(cw >> 8);
        out[16u + i * 8u + 1] = static_cast<uint8_t>(cw);
        out[16u + i * 8u + 2] = static_cast<uint8_t>(rw >> 8);
        out[16u + i * 8u + 3] = static_cast<uint8_t>(rw);
        out[16u + i * 8u + 4] = static_cast<uint8_t>(off >> 24);
        out[16u + i * 8u + 5] = static_cast<uint8_t>(off >> 16);
        out[16u + i * 8u + 6] = static_cast<uint8_t>(off >> 8);
        out[16u + i * 8u + 7] = static_cast<uint8_t>(off);
        out.resize(cursor + chunk_size);
        std::memcpy(out.data() + cursor, raw.data() + begin, chunk_size);
        cursor += chunk_size;
        const size_t pad = (16u - (cursor % 16u)) % 16u;
        out.resize(cursor + pad, 0);
        cursor += pad;
    }
    out[0] = 's'; out[1] = 'e'; out[2] = 'g'; out[3] = 's';
    out[4] = 0; out[5] = 5;
    out[6] = static_cast<uint8_t>(count >> 8);
    out[7] = static_cast<uint8_t>(count);
    const uint32_t total = static_cast<uint32_t>(raw.size());
    const uint32_t stored = static_cast<uint32_t>(out.size());
    write_be32(out, 8, total);
    write_be32(out, 12, stored);
    return out;
}

struct Curve {
    size_t pos;
    int typ;
    int n;
    bool operator==(const Curve& other) const {
        return pos == other.pos && typ == other.typ && n == other.n;
    }
};
using Tracks = std::unordered_map<std::string, Curve>;

Tracks curves(const std::vector<uint8_t>& pm) {
    check(pm.size() >= 68 && std::memcmp(pm.data(), "PMT\x01", 4) == 0 &&
              std::memcmp(pm.data() + 36, "PCG\x01", 4) == 0,
          "formato PMT");
    const size_t p = 68u + read_le32(pm, 64);
    check(p + 112u < pm.size(), "sin tabla de curvas");
    const size_t limit = std::min<size_t>(1024u, (pm.size() - p - 96u) / 8u);
    for (size_t n = 1; n <= limit; ++n) {
        const size_t q = p + 8u * n;
        if (q + 8u > pm.size() || pm[q + 7] != 0x60)
            continue;
        bool signature = true;
        for (size_t k = 0; k < 7; ++k) {
            if (pm[q + k] != 0) {
                signature = false;
                break;
            }
        }
        if (!signature)
            continue;
        size_t start = 0;
        Tracks seq;
        std::unordered_set<std::string> ambiguous;
        bool broke = false;
        for (size_t i = 0; i < n; ++i) {
            const uint64_t o = read_be32(pm, p + 4u * i);
            const uint64_t size = read_be32(pm, p + 4u * (i + n));
            if (o != start || size < 96 || q + o + size > pm.size()) {
                broke = true;
                break;
            }
            const size_t at = q + static_cast<size_t>(o);
            size_t key_end = at + 12;
            while (key_end < at + 44 && pm[key_end] != 0)
                ++key_end;
            const std::string key(reinterpret_cast<const char*>(pm.data() + at + 12),
                                  key_end - (at + 12));
            if (key.empty()) {
                broke = true;
                break;
            }
            const uint32_t typ = read_be32(pm, at + 88);
            const uint32_t count = read_be32(pm, at + 76);
            const size_t stride = typ == 2 ? 16 : typ == 3 ? 4 : typ == 4 ? 2 : 0;
            if (!stride || count == 0 || count > 2048 || count * stride + 96 > size) {
                broke = true;
                break;
            }
            const bool bip = key.rfind("Bip01", 0) == 0 &&
                             (key.find("_rotate") != std::string::npos ||
                              key.find("_translate") != std::string::npos);
            if (bip) {
                if (seq.find(key) != seq.end() || ambiguous.count(key)) {
                    if (!ambiguous.count(key)) {
                        seq.erase(key);
                        ambiguous.insert(key);
                    }
                } else {
                    seq.emplace(key, Curve{at + 96, static_cast<int>(typ), static_cast<int>(count)});
                }
            }
            start += static_cast<size_t>(size);
        }
        if (!broke && pm.size() >= q + start && pm.size() - q - start <= 32) {
            bool zeros = true;
            for (size_t k = q + start; k < pm.size(); ++k) {
                if (pm[k] != 0) {
                    zeros = false;
                    break;
                }
            }
            if (zeros && seq.size() > 12)
                return seq;
        }
    }
    fail("curvas fuera del perfil");
}

std::pair<int, int> info(const std::vector<uint8_t>& pm) {
    check(pm.size() >= 68 && std::memcmp(pm.data(), "PMT\x01", 4) == 0 &&
              std::memcmp(pm.data() + 36, "PCG\x01", 4) == 0,
          "formato PMT");
    const uint32_t rate = read_be32(pm, 16);
    const float a = read_f32be(pm, 20);
    const float b = read_f32be(pm, 24);
    check(rate == 8 && 0 <= a && a < b && b <= 20, "intervalo PMT");
    return {round_py(static_cast<double>(a) * 30.0),
            round_py(static_cast<double>(b) * 30.0)};
}

double curve_value(const std::vector<uint8_t>& pm, const Curve& c, int f) {
    const size_t at = c.pos;
    if (c.typ == 2) {
        struct Point { double t, v; };
        std::vector<Point> points;
        points.reserve(static_cast<size_t>(c.n));
        for (int i = 0; i < c.n; ++i) {
            const float t = read_f32be(pm, at + static_cast<size_t>(i) * 16u);
            const int16_t v = read_i16be(pm, at + static_cast<size_t>(i) * 16u + 4u);
            points.push_back({round_dec(static_cast<double>(t) * 30.0, 1000.0),
                              static_cast<double>(v) / 2048.0});
        }
        if (f <= points.front().t)
            return points.front().v;
        for (size_t i = 1; i < points.size(); ++i) {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            if (a.t < static_cast<double>(f) && static_cast<double>(f) <= b.t)
                return a.v + (b.v - a.v) * (static_cast<double>(f) - a.t) / (b.t - a.t);
        }
        return points.back().v;
    }
    int index = std::min(c.n - 1, std::max(0, f));
    if (c.typ == 3)
        return read_f32be(pm, at + static_cast<size_t>(index) * 4u);
    return static_cast<double>(read_i16be(pm, at + static_cast<size_t>(index) * 2u)) / 2048.0;
}

struct BlendResult {
    std::vector<uint8_t> bytes;
    int total = 0;
    int arms = 0;
    double peak = 0.0;
};

BlendResult blend(const std::vector<uint8_t>& pm, const std::vector<uint8_t>& idle) {
    const Tracks a = curves(pm);
    const Tracks b = curves(idle);
    const auto [a0, a1] = info(pm);
    const auto [b0, b1] = info(idle);
    const int span = a1 - a0;
    check(span >= 35 && span <= 180 && b1 - b0 >= 7, "duración fuera del intervalo");
    const int end = span;
    const int back = end - 2;
    const int ref_k = end -14;
    auto dst = [&](const std::string& key, int j) {
        const Curve& c = b.at(key);
        int frame = std::max(0, std::min(6, 4 + j - back));
        if (c.typ == 2)
            frame += b0;
        return curve_value(idle, c, frame);
    };
    auto angle = [](double x) { return std::remainder(x, 2.0 * 3.14159265358979323846); };
    auto alt = [&](const std::string& key) {
        std::string prefix = key.substr(0, key.size() - 1);
        std::array<std::string, 3> keys{prefix + "X", prefix + "Y", prefix + "Z"};
        for (const auto& k : keys) {
            auto ia = a.find(k);
            auto ib = b.find(k);
            if (ia == a.end() || ib == b.end() || ia->second.n < span + 1)
                return false;
        }
        auto dist = [&](const std::array<double, 3>& v, const std::array<double, 3>& src) {
            double sum = 0;
            for (size_t i = 0; i < 3; ++i) {
                const double d = angle(v[i] - src[i]);
                sum += d * d;
            }
            return sum;
        };
        std::array<double, 3> src{}, dest{};
        for (size_t i = 0; i < 3; ++i) {
            src[i] = curve_value(pm, a.at(keys[i]), ref_k);
            dest[i] = dst(keys[i], back);
        }
        const std::array<double, 3> alt_dest{
            dest[0] + 3.14159265358979323846,
            3.14159265358979323846 - dest[1],
            dest[2] + 3.14159265358979323846};
        return dist(alt_dest, src) < dist(dest, src);
    };
    std::vector<uint8_t> out = pm;
    int total = 0, arms = 0;
    double peak = 0.0;
    for (const auto& [key, c] : a) {
        const auto ib = b.find(key);
        if (ib == b.end())
            continue;
        const auto [typ, n] = std::pair{c.typ, c.n};
        if (!((typ == 3 && n == span + 1) || (typ == 4 && n == span + 1) ||
              (typ == 4 && n == span + 2)))
            continue;
        const bool rotation = key.find("_rotate") != std::string::npos;
        const bool alternate = rotation && alt(key);
        int begin = (key.find("Thigh") != std::string::npos ||
                     key.find("Calf") != std::string::npos ||
                     key.find("Foot") != std::string::npos ||
                     key.find("Toe") != std::string::npos ||
                     key.find("Bip01_translate") != std::string::npos ||
                     key.find("Bip01_rotate") != std::string::npos)
                        ? ref_k - 1
                        : ref_k;
        if (key.find("Hair") != std::string::npos ||
            key.find("Finger") != std::string::npos ||
            key.find("_Hand") != std::string::npos ||
            key.find("_wear") != std::string::npos ||
            key.find("_Wear") != std::string::npos)
            begin = ref_k + 1;
        const double ref = curve_value(pm, c, ref_k);
        double prev = curve_value(pm, c, begin);
        for (int j = begin + 1; j <= end; ++j) {
            double x = dst(key, j);
            if (alternate)
                x = key.back() == 'Y' ? 3.14159265358979323846 - x : x + 3.14159265358979323846;
            if (rotation)
                x = ref + angle(x - ref);
            const double f = curve_value(pm, c, j);
            const double w = std::min(1.0, static_cast<double>(j - begin) /
                                               static_cast<double>(back - 1 - begin));
            const double v = f + (x - f) * w * w * (3.0 - 2.0 * w);
            check(std::isfinite(v) && std::abs(v) < 10000.0, "valor de la curva");
            if (typ == 3)
                write_f32be(out, c.pos + 4u * static_cast<size_t>(j), v);
            else
                write_i16be(out, c.pos + 2u * static_cast<size_t>(j), round_py(v * 2048.0));
            if (rotation)
                peak = std::max(peak, std::abs(angle(v - prev)));
            prev = v;
        }
        if (typ == 4 && n == span + 2) {
            const size_t src = c.pos + 2u * static_cast<size_t>(end);
            const size_t dst_pos = src + 2u;
            if (dst_pos + 2u > out.size())
                fail("curva fuera de rango");
            std::memcpy(out.data() + dst_pos, out.data() + src, 2u);
        }
        if (key.find("Arm") != std::string::npos || key.find("Forearm") != std::string::npos)
            ++arms;
        ++total;
    }
    check(arms >= 2 && total >= 12, "insuficientes curvas de brazos o del tronco");
    return {std::move(out), total, arms, peak};
}

std::vector<uint8_t> clip(const std::vector<uint8_t>& bank, size_t base, size_t idx, size_t count) {
    if (base + 4u + idx * 8u + 8u > bank.size())
        fail("límites de la pista");
    const uint32_t off = read_be32(bank, base + 4u + idx * 8u);
    const uint32_t size = read_be32(bank, base + 4u + idx * 8u + 4u);
    check(off >= 4u + 8u * count && size >= 68 && base + off + size <= bank.size(),
          "límites de la pista");
    return std::vector<uint8_t>(bank.begin() + static_cast<ptrdiff_t>(base + off),
                                bank.begin() + static_cast<ptrdiff_t>(base + off + size));
}

std::vector<uint8_t> ritmo(const std::vector<uint8_t>& base, const std::vector<uint8_t>& idle) {
    const Tracks a = curves(base);
    const Tracks b = curves(idle);
    std::vector<uint8_t> out = base;
    check(info(base) == std::pair{0, 90} && info(idle) == std::pair{7, 57},
          "Tiempos diferentes de Klaus.");
    static constexpr std::array<std::pair<int, double>, 8> knots{{
        {61, 67}, {64, 69}, {67, 72}, {70, 74.5}, {72, 76}, {86, 86}, {87, 87}, {88, 88}}};
    auto old = [&](int j) {
        for (size_t i = 0; i + 1 < knots.size(); ++i) {
            const auto [t, f] = knots[i];
            const auto [t1, f1] = knots[i + 1];
            if (j <= t1)
                return f + (f1 - f) * static_cast<double>(j - t) / static_cast<double>(t1 - t);
        }
        return static_cast<double>(j);
    };
    int changed = 0;
    for (const auto& [key, c] : a) {
        if (!((c.typ == 3 && c.n == 91) || (c.typ == 4 && c.n == 92)))
            continue;
        const auto ib = b.find(key);
        check(ib != b.end(), "Canal sin referencia de espera.");
        const bool rot = key.find("_rotate") != std::string::npos;
        auto dif = [&](double x) {
            return rot ? std::remainder(x, 2.0 * 3.14159265358979323846) : x;
        };
        auto at = [&](double t) {
            const int i = static_cast<int>(t);
            const double x = curve_value(base, c, i);
            return x + dif(curve_value(base, c, i + 1) - x) * (t - i);
        };
        auto pose = [&](int j) {
            const double t = old(j);
            double v = at(t);
            if (64 <= j && j <= 84 && rot) {
                const double d = (key.find("Arm") != std::string::npos ||
                                  key.find("Forearm") != std::string::npos) ? 0.85 : 0.55;
                v += 0.25 * (dif(at(t - d) - v) + dif(at(t + d) - v));
            }
            if (j < 66) {
                const double dest = curve_value(idle, ib->second, ib->second.typ == 2 ? 11 : 4);
                const double w = static_cast<double>(j - 61) / 5.0;
                v += dif(dest - v) * (1.0 - w * w * (3.0 - 2.0 * w));
            }
            return v;
        };
        for (int j = 61; j < 87; ++j) {
            const double v = pose(j);
            check(std::isfinite(v), "Valor de pose inválido.");
            if (c.typ == 3)
                write_f32be(out, c.pos + 4u * static_cast<size_t>(j), v);
            else
                write_i16be(out, c.pos + 2u * static_cast<size_t>(j), round_py(v * 2048.0));
        }
        ++changed;
    }
    check(changed == 115, "Contagem de curvas diferente da captura.");
    check(curves(out) == a, "A estrutura da animação mudou.");
    return out;
}

struct Peak {
    std::string side;
    double speed;
    int frame;
};

std::vector<Peak> arm_motion(const std::vector<uint8_t>& pm) {
    const auto [a, b] = info(pm);
    const int span = b - a;
    const Tracks tracks = curves(pm);
    std::vector<Peak> peaks;
    for (const char* side : {"L", "R"}) {
        const std::string prefix = std::string("Bip01_") + side + "_";
        std::vector<Curve> group;
        for (const auto& [key, c] : tracks) {
            if (key.rfind(prefix, 0) == 0 &&
                (key.find("UpperArm_rotate") != std::string::npos ||
                 key.find("Forearm_rotate") != std::string::npos) &&
                (c.typ == 3 || c.typ == 4) && c.n >= span + 1)
                group.push_back(c);
        }
        if (group.size() < 2)
            continue;
        auto distance = [&](int j) {
            double sum = 0.0;
            for (const auto& c : group) {
                const double d = std::remainder(curve_value(pm, c, j) -
                                                    curve_value(pm, c, j - 1),
                                                2.0 * 3.14159265358979323846);
                sum += d * d;
            }
            return std::sqrt(sum);
        };
        std::vector<double> speeds;
        speeds.reserve(static_cast<size_t>(span));
        for (int j = 1; j <= span; ++j)
            speeds.push_back(distance(j));
        bool have = false;
        double best_speed = -1.0;
        int best_frame = 0;
        for (int j = std::max(2, span / 2); j < span - 1; ++j) {
            const double value = round_dec((speeds[static_cast<size_t>(j - 2)] +
                                            speeds[static_cast<size_t>(j - 1)] +
                                            speeds[static_cast<size_t>(j)]) / 3.0,
                                           10000.0);
            if (!have || value > best_speed || (value == best_speed && j + a > best_frame)) {
                have = true;
                best_speed = value;
                best_frame = j + a;
            }
        }
        if (have)
            peaks.push_back({side, best_speed, best_frame});
    }
    return peaks;
}

std::vector<uint8_t> resample(const std::vector<uint8_t>& pm, const std::vector<uint8_t>& idle,
                              const Profile& pr, const std::vector<uint8_t>& original) {
    if (pr.index == kKlausIndex)
        return ritmo(pm, idle);
    const Tracks tracks = curves(pm);
    const Tracks rest = curves(idle);
    const int span = pr.gesture1 - pr.gesture0;
    std::vector<uint8_t> out = pm;
    const auto peaks = arm_motion(original);
    int peak = span - 17;
    if (!peaks.empty()) {
        const Peak* best = &peaks.front();
        for (const auto& p : peaks)
            if (p.speed > best->speed)
                best = &p;
        peak = best->frame - pr.gesture0;
    }
    const int pivot = std::min(span - 17, std::max({span - 45, peak, 10}));
    std::array<std::pair<int, int>, 6> a{};
    a[0] = {0, pivot - 6};
    a[1] = {3, pivot - 4};
    a[2] = {6, pivot - 1};
    a[3] = {8, pivot + 1};
    a[4] = {11, pivot + 3};
    a[5] = {27, span - 2};
    std::vector<double> times;
    times.reserve(28);
    for (int j = 0; j < 28; ++j) {
        for (size_t i = 0; i + 1 < a.size(); ++i) {
            if (a[i].first <= j && j <= a[i + 1].first) {
                times.push_back(a[i].second +
                                static_cast<double>(a[i + 1].second - a[i].second) *
                                    static_cast<double>(j - a[i].first) /
                                    static_cast<double>(a[i + 1].first - a[i].first));
                break;
            }
        }
    }
    check(times.size() == 28 && std::is_sorted(times.begin(), times.end()), "Ritmo inconsistente.");
    int arms = 0;
    for (const auto& [key, c] : tracks) {
        const auto ir = rest.find(key);
        if (ir == rest.end())
            continue;
        if (!((c.typ == 3 && c.n == span + 1) || (c.typ == 4 && c.n == span + 1) ||
              (c.typ == 4 && c.n == span + 2)))
            continue;
        const bool rotation = key.find("_rotate") != std::string::npos;
        auto delta = [&](double x) {
            return rotation ? std::remainder(x, 2.0 * 3.14159265358979323846) : x;
        };
        auto at = [&](double t) {
            const int i = static_cast<int>(t);
            const double v = curve_value(original, c, i);
            return v + delta(curve_value(original, c, i + 1) - v) * (t - i);
        };
        const double dst = curve_value(idle, ir->second,
                                       ir->second.typ == 2 ? pr.rest : 4);
        for (int j = 0; j < 28; ++j) {
            const double t = times[static_cast<size_t>(j)];
            double v = at(t);
            if (rotation && 3 <= j && j <= 23)
                v += 0.25 * (delta(at(t - 0.8) - v) + delta(at(t + 0.8) - v));
            if (j < 5) {
                const double w = static_cast<double>(j) / 5.0;
                v += delta(dst - v) * (1.0 - w * w * (3.0 - 2.0 * w));
            }
            if (j > 11) {
                const double fraction = std::min(1.0, static_cast<double>(j - 11) / 15.0);
                const double weight = fraction * fraction * (3.0 - 2.0 * fraction);
                const int rest_frame = std::max(0, j - 23) + (ir->second.typ == 2 ? pr.idle0 : 0);
                const double home = curve_value(idle, ir->second, rest_frame);
                v += delta(home - v) * weight;
            }
            check(std::isfinite(v), "Muestra inválida");
            const int ix = span - 29 + j;
            if (c.typ == 3)
                write_f32be(out, c.pos + 4u * static_cast<size_t>(ix), v);
            else
                write_i16be(out, c.pos + 2u * static_cast<size_t>(ix), round_py(v * 2048.0));
        }
        if (key.find("Arm") != std::string::npos || key.find("Forearm") != std::string::npos)
            ++arms;
    }
    check(arms >= 2 && curves(out) == tracks && info(out) == info(pm),
          "Faltan curvas de brazo.");
    return out;
}

bool contains_ci_ignore_case(const std::string& haystack, const std::string& needle) {
    if (needle.empty())
        return true;
    const std::string h = lower_ascii(haystack);
    const std::string n = lower_ascii(needle);
    return h.find(n) != std::string::npos;
}

std::filesystem::path find_ci_file(const std::filesystem::path& dir, const std::string& name) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec))
        return {};
    const auto direct = dir / name;
    if (std::filesystem::is_regular_file(direct, ec))
        return direct;
    const std::string wanted = lower_ascii(name);
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec)
            break;
        if (!entry.is_regular_file(ec))
            continue;
        if (lower_ascii(entry.path().filename().string()) == wanted)
            return entry.path();
    }
    return {};
}

std::filesystem::path resolve_bin(const std::filesystem::path& root_or_bin) {
    std::error_code ec;
    if (std::filesystem::is_regular_file(root_or_bin, ec))
        return root_or_bin;
    const auto try_dir = [&](const std::filesystem::path& dir) {
        return find_ci_file(dir, "D00.BIN");
    };
    if (std::filesystem::is_directory(root_or_bin, ec)) {
        if (auto p = try_dir(root_or_bin / "PS3_GAME" / "USRDIR"); !p.empty())
            return p;
        if (auto p = try_dir(root_or_bin / "USRDIR"); !p.empty())
            return p;
        if (auto p = try_dir(root_or_bin); !p.empty())
            return p;
    }
    return {};
}

std::string public_sha256_hex(const std::vector<uint8_t>& data) {
    return sha256_hex(data);
}

} // namespace

std::string digest_sha256_hex(const std::vector<uint8_t>& data) {
    return public_sha256_hex(data);
}

bool unpack_segs(const std::vector<uint8_t>& input, std::vector<uint8_t>& output,
                 std::string& error) {
    try {
        check(input.size() >= 16 && std::memcmp(input.data(), "segs", 4) == 0, "SEGS diferente");
        const uint16_t version = read_be16(input, 4);
        const uint16_t n = read_be16(input, 6);
        const uint32_t size = read_be32(input, 8);
        const uint32_t stored = read_be32(input, 12);
        check(version == 5 && n > 0 && n <= 128 && size <= 8388608u && stored == input.size(),
              "SEGS diferente");
        std::vector<uint8_t> out;
        out.reserve(size);
        for (uint16_t k = 0; k < n; ++k) {
            const size_t desc = 16u + 8u * k;
            check(desc + 8u <= input.size(), "limites SEGS");
            uint32_t c = read_be16(input, desc);
            uint32_t d = read_be16(input, desc + 2);
            const uint32_t start = read_be32(input, desc + 4);
            const size_t p = start & ~1u;
            if (c == 0) c = 65536;
            if (d == 0) d = 65536;
            check(p >= 16u + 8u * n && p + c <= input.size(), "limites SEGS");
            std::vector<uint8_t> raw;
            if (start & 1u) {
                check(inflate_raw(input.data() + p, c, d, raw), "bloco SEGS");
            } else {
                raw.assign(input.begin() + static_cast<ptrdiff_t>(p),
                           input.begin() + static_cast<ptrdiff_t>(p + c));
            }
            check(raw.size() == d, "tamanho SEGS");
            out.insert(out.end(), raw.begin(), raw.end());
        }
        check(out.size() == size, "tamanho do banco");
        output = std::move(out);
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

bool D00Archive::open(const std::filesystem::path& root_or_bin, std::string& error) {
    try {
        const auto bin_path = resolve_bin(root_or_bin);
        check(!bin_path.empty(), "D00.BIN no encontrado");
        const auto arc_path = find_ci_file(bin_path.parent_path(), "D00.ARC");
        check(!arc_path.empty(), "D00.ARC no encontrado");
        std::error_code ec;
        const auto file_size = std::filesystem::file_size(bin_path, ec);
        check(!ec && file_size > 0 && file_size <= 67108864u, "D00.BIN inválido");
        std::ifstream in(bin_path, std::ios::binary);
        check(static_cast<bool>(in), "no se pudo abrir D00.BIN");
        std::vector<uint8_t> bin(static_cast<size_t>(file_size));
        in.read(reinterpret_cast<char*>(bin.data()), static_cast<std::streamsize>(bin.size()));
        check(in.gcount() == static_cast<std::streamsize>(bin.size()), "lectura D00.BIN incompleta");
        check(bin.size() >= 0x24u && std::memcmp(bin.data(), "PAA\0", 4) == 0, "índice PAA inválido");
        const uint32_t count = read_be32(bin, 8);
        const size_t off_table = 0x20u + static_cast<size_t>(count) * 16u;
        check(count > 0 && off_table + static_cast<size_t>(count) * 4u <= bin.size(),
              "índice PAA inválido");
        const auto arc_size = std::filesystem::file_size(arc_path, ec);
        check(!ec && arc_size > 0, "D00.ARC inválido");
        std::vector<uint32_t> sizes(count), offsets(count);
        for (uint32_t i = 0; i < count; ++i) {
            sizes[i] = read_be32(bin, 0x20u + static_cast<size_t>(i) * 16u + 4u);
            offsets[i] = read_be32(bin, off_table + static_cast<size_t>(i) * 4u);
            if (sizes[i])
                check(uint64_t(offsets[i]) + sizes[i] <= arc_size, "recurso fuera de D00.ARC");
        }
        arc_.open(arc_path, std::ios::binary);
        check(static_cast<bool>(arc_), "no se pudo abrir D00.ARC");
        arc_path_ = arc_path;
        arc_size_ = arc_size;
        count_ = count;
        sizes_ = std::move(sizes);
        offsets_ = std::move(offsets);
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

bool D00Archive::read(uint32_t index, std::vector<uint8_t>& output, std::string& error) {
    try {
        check(index < count_, "recurso fuera del índice");
        const uint32_t size = sizes_[index];
        check(size > 0 && size <= 2097152u, "tamaño de recurso inválido");
        check(uint64_t(offsets_[index]) + size <= arc_size_, "recurso fuera de D00.ARC");
        output.resize(size);
        arc_.clear();
        arc_.seekg(static_cast<std::streamoff>(offsets_[index]), std::ios::beg);
        arc_.read(reinterpret_cast<char*>(output.data()), static_cast<std::streamsize>(size));
        check(arc_.gcount() == static_cast<std::streamsize>(size), "lectura incompleta");
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

bool build_profile(D00Archive& archive, const Profile& profile,
                   std::vector<uint8_t>& output, std::string& error) {
    try {
        std::vector<uint8_t> raw_bank, pm;
        check(archive.read(static_cast<uint32_t>(profile.bank), raw_bank, error), "banco");
        check(archive.read(static_cast<uint32_t>(profile.motion), pm, error), "movimiento");
        check(lower_ascii(sha256_hex(raw_bank)) == lower_ascii(profile.bank_sha256),
              std::string("recursos de ") + profile.name + " diferentes");
        check(lower_ascii(sha256_hex(pm)) == lower_ascii(profile.motion_sha256),
              std::string("recursos de ") + profile.name + " diferentes");
        std::vector<uint8_t> bank;
        const bool packed = raw_bank.size() >= 4 && std::memcmp(raw_bank.data(), "segs", 4) == 0;
        if (packed) {
            check(unpack_segs(raw_bank, bank, error), "SEGS inválido");
        } else {
            bank = raw_bank;
        }
        check(bank.size() > 320 && read_be32(bank, 0) == 2u && read_be32(bank, 4) == 32u &&
                  read_be32(bank, 8) == bank.size() - 32u &&
                  read_be32(bank, 32) == static_cast<uint32_t>(profile.count) * 2u,
              "Estructura diferente");
        const auto a = clip(bank, 32, 3, static_cast<size_t>(profile.count));
        const auto b = clip(bank, 32, 8, static_cast<size_t>(profile.count));
        const auto c = clip(bank, 32, 9, static_cast<size_t>(profile.count));
        check(info(a) == std::pair{profile.idle0, profile.idle1} &&
                  info(b) == std::pair{profile.charge0, profile.charge1} &&
                  info(pm) == std::pair{profile.gesture0, profile.gesture1},
              "Tempos diferentes");
        const size_t src = profile.index == kHeroIndex ? 0u : 3u;
        if (src == 0) {
            check(bank.size() >= 116, "límites de la pista");
            check(std::memcmp(bank.data() + 108, bank.data() + 36, 8) == 0 &&
                      c == clip(bank, 32, 0, static_cast<size_t>(profile.count)),
                  "Sem pista repetida");
            check(info(c) == std::pair{20, 124}, "Reserva del protagonista diferente");
        } else {
            check(bank.size() >= 116 && bank.size() >= 36 + 8 * 3 + 8,
                  "límites de la pista");
            check(std::memcmp(bank.data() + 108, bank.data() + 36 + 8 * 3, 8) == 0 &&
                      c == clip(bank, 32, 3, static_cast<size_t>(profile.count)),
                  "Sem pista repetida");
        }
        const auto blended = blend(pm, a).bytes;
        const auto motion = resample(blended, a, profile, pm);
        std::vector<uint8_t> trial = bank;
        const size_t padded = (pm.size() + 15u) & ~size_t(15u);
        write_be32(trial, 108, static_cast<uint32_t>(bank.size() - 32u));
        write_be32(trial, 112, static_cast<uint32_t>(padded));
        trial.insert(trial.end(), motion.begin(), motion.end());
        trial.insert(trial.end(), padded - pm.size() + 16u, 0);
        write_be32(trial, 8, static_cast<uint32_t>(trial.size() - 32u));
        for (size_t i = 0; i < static_cast<size_t>(profile.count); ++i) {
            if (i == 9)
                continue;
            check(clip(trial, 32, i, static_cast<size_t>(profile.count)) ==
                      clip(bank, 32, i, static_cast<size_t>(profile.count)),
                  "Outro clipe mudou");
        }
        const auto clip9 = clip(trial, 32, 9, static_cast<size_t>(profile.count));
        check(clip9.size() >= pm.size() && motion.size() == pm.size() &&
                  std::equal(motion.begin(), motion.end(), clip9.begin()),
              "Falha no gesto");
        if (packed)
            output = pack_segs_uncompressed(trial);
        else
            output = trial;
        std::vector<uint8_t> roundtrip;
        if (output.size() >= 4 && std::memcmp(output.data(), "segs", 4) == 0) {
            check(unpack_segs(output, roundtrip, error), "Falha no pacote");
        } else {
            roundtrip = output;
        }
        check(roundtrip == trial, "Falha no pacote");
        if (profile.index == kKlausIndex) {
            const std::vector<uint8_t> klaus_raw = roundtrip;
            check(sha256_hex(klaus_raw) ==
                      "49b7382320ae4f890f988b8e21a0560b85a741d7ca2b2e0e41e40aad0c2c6f25",
                  "Klaus divergiu do movimento aprovado.");
        }
        return true;
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

} // namespace arena31::motion
