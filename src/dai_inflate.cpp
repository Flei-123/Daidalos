// DEFLATE decoder (RFC 1951) and its zlib wrapper (RFC 1950), written from scratch.
//
// The engine has no third party dependency, and that is not
// vanity: every dependency is a build system, a licence and a supply chain
// problem on every platform you ever port to. Inflate is ~200 lines, and it
// is verified against zlib-produced files in tests/test_image.cpp.
//
// Every texture of a game that starts for the first time comes through here, so
// codes are looked up whole instead of bit by bit and matches copied in words.

#include "dai_png.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace daiimg {

namespace {

const int LONGEST_CODE = 15;

struct BitReader {
    const uint8_t *p, *end;
    uint64_t held = 0;              // the next bit lowest
    int count = 0;
    bool bad = false;               // asked for more than there is

    BitReader(const uint8_t *d, size_t n) : p(d), end(d + n) {}

    // At least 56 bits, or all that are left. A length code, its extra bits, a
    // distance code and its extra bits are 48.
    void refill() {
        if (end - p >= 8) {
            uint64_t next;
            std::memcpy(&next, p, 8);       // little endian, as every target is
            held |= next << count;
            const int bytes = (63 - count) >> 3;
            p += bytes;
            count += bytes * 8;
            held &= ~0ull >> (64 - count);
            return;
        }
        while (count <= 56 && p < end) { held |= (uint64_t)*p++ << count; count += 8; }
    }
    void drop(int n) {
        if (n > count) { bad = true; n = count; }
        held = n < 64 ? held >> n : 0;
        count -= n;
    }
    // Without a refill: the caller has made sure of the bits.
    uint32_t take(int n) {
        const uint32_t v = (uint32_t)(held & ((1ull << n) - 1));
        drop(n);
        return v;
    }
    uint32_t bits(int n) {
        if (count < n) refill();
        return take(n);
    }
    // Back to whole bytes: gives the unread ones back.
    void align() {
        p -= count >> 3;
        held = 0;
        count = 0;
    }
};

// Canonical Huffman table. Codes up to QUICK bits are looked up at once; the few
// longer ones are found by walking the code lengths.
struct Huffman {
    static const int QUICK = 10;
    uint16_t quick[1 << QUICK];             // symbol << 4 | length, 0 for a longer code
    uint16_t counts[LONGEST_CODE + 1];      // number of codes per length
    uint16_t symbols[288];                  // ordered by code

    void build(const uint8_t *lengths, int n) {
        uint16_t offs[LONGEST_CODE + 2] = {}, next[LONGEST_CODE + 2] = {};
        std::memset(counts, 0, sizeof(counts));
        std::memset(symbols, 0, sizeof(symbols));
        std::memset(quick, 0, sizeof(quick));
        for (int i = 0; i < n; ++i) counts[lengths[i]]++;
        counts[0] = 0;
        for (int i = 1; i <= LONGEST_CODE; ++i) {
            offs[i + 1] = (uint16_t)(offs[i] + counts[i]);
            next[i + 1] = (uint16_t)((next[i] + counts[i]) << 1);
        }
        for (int i = 0; i < n; ++i) {
            const int length = lengths[i];
            if (!length) continue;
            symbols[offs[length]++] = (uint16_t)i;
            fill_quick(next[length]++, length, i);
        }
    }

    int decode(BitReader &br) const {
        const uint16_t entry = quick[br.held & ((1u << QUICK) - 1)];
        if (entry) { br.drop(entry & 15); return entry >> 4; }
        return walk(br);
    }

private:
    // A code is stored with its first bit lowest, whatever follows it.
    void fill_quick(uint32_t code, int length, int symbol) {
        if (length > QUICK || code >> length) return;
        uint32_t reversed = 0;
        for (int b = 0; b < length; ++b) reversed |= (code >> b & 1) << (length - 1 - b);
        for (uint32_t at = reversed; at < 1u << QUICK; at += 1u << length) quick[at] = (uint16_t)(symbol << 4 | length);
    }

    int walk(BitReader &br) const {
        int code = 0, first = 0, index = 0;
        for (int length = 1; length <= LONGEST_CODE; ++length) {
            code |= (int)(br.held >> (length - 1) & 1);
            const int count = counts[length];
            if (code - first < count) { br.drop(length); return symbols[index + (code - first)]; }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }
};

const uint16_t LEN_BASE[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
const uint8_t  LEN_EXTRA[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
const uint16_t DIST_BASE[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
const uint8_t  DIST_EXTRA[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

// The bytes unpacked so far. There is always room for a match and what copying
// it in words writes beyond its end.
class Output {
public:
    explicit Output(std::vector<uint8_t> &bytes) : bytes_(bytes), size_(bytes.size()) { bytes_.resize(bytes_.capacity()); }
    ~Output() { bytes_.resize(size_); }

    size_t size() const { return size_; }
    void make_room(size_t more) {
        if (size_ + more > bytes_.size()) bytes_.resize(std::max(bytes_.size() * 2, size_ + more + 65536));
    }
    void put(uint8_t v) { bytes_[size_++] = v; }
    void put(const uint8_t *from, size_t n) {
        make_room(n);
        if (n) std::memcpy(&bytes_[size_], from, n);
        size_ += n;
    }
    void repeat(size_t distance, size_t length) {
        uint8_t *to = &bytes_[size_];
        const uint8_t *from = to - distance;
        size_ += length;
        if (distance >= 8) for (size_t i = 0; i < length; i += 8) std::memcpy(to + i, from + i, 8);
        else if (distance == 1) std::memset(to, *from, length);
        else for (size_t i = 0; i < length; ++i) to[i] = from[i];
    }

private:
    std::vector<uint8_t> &bytes_;
    size_t size_;
};

bool inflate_block(BitReader &br, const Huffman &lit, const Huffman &dist, Output &out, size_t limit) {
    for (;;) {
        if (out.size() > limit) return false;
        out.make_room(INFLATE_ROOM);
        br.refill();
        int sym = lit.decode(br);
        for (int more = 2; more && sym >= 0 && sym < 256 && !br.bad; --more) {     // three fit into one refill
            out.put((uint8_t)sym);
            sym = lit.decode(br);
        }
        if (sym < 0 || br.bad) return false;
        if (sym < 256) { out.put((uint8_t)sym); continue; }
        if (sym == 256) return true;
        sym -= 257;
        if (sym >= 29) return false;
        br.refill();
        const size_t length = LEN_BASE[sym] + br.take(LEN_EXTRA[sym]);
        const int dsym = dist.decode(br);
        if (dsym < 0 || dsym >= 30) return false;
        const size_t distance = DIST_BASE[dsym] + br.take(DIST_EXTRA[dsym]);
        if (br.bad || distance > out.size()) return false;
        out.repeat(distance, length);
    }
}

void fixed_tables(Huffman &lit, Huffman &dist) {
    uint8_t l[288];
    for (int i = 0; i < 144; ++i) l[i] = 8;
    for (int i = 144; i < 256; ++i) l[i] = 9;
    for (int i = 256; i < 280; ++i) l[i] = 7;
    for (int i = 280; i < 288; ++i) l[i] = 8;
    lit.build(l, 288);
    uint8_t d[30];
    for (int i = 0; i < 30; ++i) d[i] = 5;
    dist.build(d, 30);
}

bool dynamic_tables(BitReader &br, Huffman &lit, Huffman &dist) {
    static const uint8_t ORDER[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    const int hlit = (int)br.bits(5) + 257;
    const int hdist = (int)br.bits(5) + 1;
    const int hclen = (int)br.bits(4) + 4;
    uint8_t clen[19] = {0};
    for (int i = 0; i < hclen; ++i) clen[ORDER[i]] = (uint8_t)br.bits(3);
    Huffman code_huff;
    code_huff.build(clen, 19);

    uint8_t lengths[288 + 32] = {0};
    int i = 0;
    while (i < hlit + hdist) {
        br.refill();
        const int sym = code_huff.decode(br);
        if (sym < 0 || br.bad) return false;
        if (sym < 16) { lengths[i++] = (uint8_t)sym; continue; }
        if (sym == 16 && i == 0) return false;
        const uint8_t value = sym == 16 ? lengths[i - 1] : 0;
        int rep = sym == 16 ? 3 + (int)br.take(2) : sym == 17 ? 3 + (int)br.take(3) : 11 + (int)br.take(7);
        while (rep-- && i < hlit + hdist) lengths[i++] = value;
    }
    lit.build(lengths, hlit);
    dist.build(lengths + hlit, hdist);
    return true;
}

bool stored_block(BitReader &br, Output &out, size_t limit) {
    br.align();
    if (br.end - br.p < 4) return false;
    const size_t length = (size_t)(br.p[0] | (br.p[1] << 8));
    br.p += 4;
    if ((size_t)(br.end - br.p) < length) return false;
    out.put(br.p, length);
    br.p += length;
    return out.size() <= limit;
}

} // namespace

// Raw DEFLATE stream -> bytes.
bool inflate_raw(const uint8_t *data, size_t size, std::vector<uint8_t> &bytes, size_t limit) {
    BitReader br(data, size);
    Output out(bytes);
    for (;;) {
        const uint32_t final_block = br.bits(1), type = br.bits(2);
        if (br.bad || type == 3) return false;
        if (type == 0) {
            if (!stored_block(br, out, limit)) return false;
        } else {
            Huffman lit, dist;
            if (type == 1) fixed_tables(lit, dist);
            else if (!dynamic_tables(br, lit, dist)) return false;
            if (!inflate_block(br, lit, dist, out, limit)) return false;
        }
        if (final_block) return true;
    }
}

// zlib wrapper (RFC 1950): 2 byte header, deflate stream, adler32.
bool inflate_zlib(const uint8_t *data, size_t size, std::vector<uint8_t> &out) {
    if (size < 6) return false;
    if ((data[0] & 0x0f) != 8) return false;          // must be deflate
    if (((data[0] << 8) | data[1]) % 31 != 0) return false;
    if (data[1] & 0x20) return false;                 // preset dictionary: no
    if (inflate_raw(data + 2, size - 6, out, SIZE_MAX)) return true;

    // The stream did not finish. Two things can be true at once here, and
    // treating them as one is what threw a readable picture away:
    //
    //   1. the last four bytes are the adler32 checksum - UNLESS the file was
    //      truncated, in which case they are the last four bytes of the data
    //      and skipping them removes real bits from the end;
    //   2. whatever WAS unpacked before it stopped is still correct. Deflate
    //      is sequential: byte 4000 does not become wrong because byte 90000
    //      never arrived.
    //
    // So: try again over the whole tail, keep whichever attempt recovered
    // more, and hand it back with a false. The caller decides whether what
    // arrived is enough to be a picture - see read_png, which draws the rows
    // it got instead of showing nothing at all.
    std::vector<uint8_t> tail;
    inflate_raw(data + 2, size - 2, tail, SIZE_MAX);
    if (tail.size() > out.size()) out.swap(tail);
    return false;
}

} // namespace daiimg
