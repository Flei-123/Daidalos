// Greedy LZ77 over a hash chain, one dynamic Huffman table per block, or the
// bytes as they are where that is smaller (noise).
#include "dai_deflate.hpp"

#include "dai_parallel.hpp"

#include <algorithm>
#include <cstring>

namespace daiimg {

namespace {

const size_t BLOCK = 128 * 1024;
const size_t WINDOW = 32768;
const int MIN_MATCH = 3, MAX_MATCH = 258;
/* Candidates looked at per position: more finds a little, and takes longer. */
const int CHAIN = 12;
const int HASH_BITS = 15;

const int LITERALS = 286, DISTANCES = 30, LENGTHS = 19;
const int END_OF_BLOCK = 256;
const int MAX_BITS = 15, MAX_LENGTH_BITS = 7;

const uint16_t LEN_BASE[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,
                                67,83,99,115,131,163,195,227,258 };
const uint8_t  LEN_EXTRA[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
const uint16_t DIST_BASE[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
                                 1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
const uint8_t  DIST_EXTRA[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
/* The order the lengths of the length codes are stored in, RFC 1951 3.2.7. */
const uint8_t  LENGTH_ORDER[LENGTHS] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };

template <int N> int slot_of(const uint16_t (&base)[N], int value) {
    return (int)(std::upper_bound(base, base + N, (uint16_t)value) - base) - 1;
}

// Least significant bit first, the order deflate packs a byte in.
class BitString {
public:
    void put(uint32_t value, int count) {
        pending_ |= (uint64_t)value << held_;
        for (held_ += count; held_ >= 8; held_ -= 8) {
            bytes_.push_back((uint8_t)pending_);
            pending_ >>= 8;
        }
    }
    void align() { if (held_) put(0, 8 - held_); }
    void append(const BitString &other) {
        for (uint8_t b : other.bytes_) put(b, 8);
        if (other.held_) put((uint32_t)other.pending_, other.held_);
    }
    std::vector<uint8_t> &bytes() { return bytes_; }

private:
    std::vector<uint8_t> bytes_;
    uint64_t pending_ = 0;
    int held_ = 0;
};

struct Code {
    std::vector<uint8_t>  bits;      /* 0 = the symbol does not occur */
    std::vector<uint16_t> word;      /* reversed, ready for BitString */
};

/* Code lengths of a Huffman tree over `count`, none above `limit`. */
std::vector<uint8_t> code_lengths(const std::vector<uint32_t> &count, int limit) {
    struct Node { uint64_t weight; int parent; };
    std::vector<int> used;
    for (size_t s = 0; s < count.size(); ++s) if (count[s]) used.push_back((int)s);
    std::vector<uint8_t> bits(count.size(), 0);
    /* A reader wants a complete code, so a lone symbol gets a partner. */
    for (int s = 0; used.size() < 2; ++s)
        if (std::find(used.begin(), used.end(), s) == used.end()) used.push_back(s);
    std::sort(used.begin(), used.end(), [&](int a, int b) { return count[a] != count[b] ? count[a] < count[b] : a < b; });

    const int leaves = (int)used.size();
    std::vector<Node> nodes;
    for (int s : used) nodes.push_back({ count[s], -1 });
    int leaf = 0, inner = leaves;
    auto lightest = [&] {
        const bool take_leaf = leaf < leaves && (inner >= (int)nodes.size() || nodes[leaf].weight <= nodes[inner].weight);
        return take_leaf ? leaf++ : inner++;
    };
    for (int joined = 1; joined < leaves; ++joined) {
        const int a = lightest(), b = lightest(), parent = (int)nodes.size();
        nodes.push_back({ nodes[a].weight + nodes[b].weight, -1 });
        nodes[a].parent = nodes[b].parent = parent;
    }
    std::vector<int> depth(nodes.size(), 0), per_length(limit + 1, 0);
    for (int n = (int)nodes.size() - 2; n >= 0; --n) {
        depth[n] = depth[nodes[n].parent] + 1;
        if (n < leaves) ++per_length[std::min(depth[n], limit)];
    }
    /* Cutting deep leaves off at the limit overfills the code: make room by
     * moving a shorter one down until the lengths fit again. */
    uint32_t space = 0;
    for (int l = 1; l <= limit; ++l) space += (uint32_t)per_length[l] << (limit - l);
    for (; space > 1u << limit; --space) {
        int l = limit - 1;
        while (!per_length[l]) --l;
        --per_length[l];
        per_length[l + 1] += 2;
        --per_length[limit];
    }
    int next = 0;
    for (int l = limit; l >= 1; --l) for (int i = 0; i < per_length[l]; ++i) bits[used[next++]] = (uint8_t)l;
    return bits;
}

Code make_code(const std::vector<uint32_t> &count, int limit) {
    Code code;
    code.bits = code_lengths(count, limit);
    code.word.assign(count.size(), 0);
    uint32_t next = 0;
    for (int l = 1; l <= limit; ++l, next <<= 1)
        for (size_t s = 0; s < count.size(); ++s) {
            if (code.bits[s] != l) continue;
            uint32_t reversed = 0;
            for (int b = 0; b < l; ++b) reversed |= ((next >> b) & 1u) << (l - 1 - b);
            code.word[s] = (uint16_t)reversed;
            ++next;
        }
    return code;
}

/* A literal, or a match when `distance` is not 0. */
struct Token { uint16_t value, distance; };

class MatchFinder {
public:
    MatchFinder(const uint8_t *data, size_t from, size_t end)
        : data_(data), origin_(from > WINDOW ? from - WINDOW : 0), end_(end),
          head_((size_t)1 << HASH_BITS, -1), previous_(end - origin_, -1) {
        for (size_t i = origin_; i < from; ++i) enter(i);
    }

    void enter(size_t i) {
        if (i + MIN_MATCH > end_) return;
        int32_t &head = head_[hash(i)];
        previous_[i - origin_] = head;
        head = (int32_t)(i - origin_);
    }

    Token best(size_t i) const {
        Token token = { data_[i], 0 };
        if (i + MIN_MATCH > end_) return token;
        const int longest = (int)std::min<size_t>(MAX_MATCH, end_ - i);
        int length = MIN_MATCH - 1;
        int32_t candidate = head_[hash(i)];
        for (int tries = 0; tries < CHAIN && candidate >= 0 && length < longest; ++tries) {
            const size_t at = origin_ + (size_t)candidate;
            if (i - at > WINDOW) break;
            if (data_[at + length] == data_[i + length]) {
                int l = 0;
                while (l < longest && data_[at + l] == data_[i + l]) ++l;
                if (l > length) { length = l; token = { (uint16_t)l, (uint16_t)(i - at) }; }
            }
            candidate = previous_[(size_t)candidate];
        }
        return token;
    }

private:
    uint32_t hash(size_t i) const {
        const uint32_t three = data_[i] | (uint32_t)data_[i + 1] << 8 | (uint32_t)data_[i + 2] << 16;
        return (three * 2654435761u) >> (32 - HASH_BITS);
    }

    const uint8_t *data_;
    size_t origin_, end_;
    std::vector<int32_t> head_, previous_;
};

std::vector<Token> find_tokens(const uint8_t *data, size_t from, size_t end) {
    MatchFinder finder(data, from, end);
    std::vector<Token> tokens;
    tokens.reserve((end - from) / 2);
    for (size_t i = from; i < end; ) {
        const Token token = finder.best(i);
        tokens.push_back(token);
        const size_t covered = token.distance ? token.value : 1;
        for (size_t k = 0; k < covered; ++k) finder.enter(i + k);
        i += covered;
    }
    return tokens;
}

/* The code lengths as deflate stores them: runs are symbols 16, 17 and 18. */
struct Run { uint8_t symbol, extra, extra_bits; };

std::vector<Run> run_lengths(const std::vector<uint8_t> &lengths) {
    std::vector<Run> runs;
    for (size_t i = 0; i < lengths.size(); ) {
        size_t same = 1;
        while (i + same < lengths.size() && lengths[i + same] == lengths[i]) ++same;
        const uint8_t value = lengths[i];
        i += same;
        if (value) { runs.push_back({ value, 0, 0 }); --same; }
        while (same) {
            const size_t most = value ? 6 : 138, take = std::min(same, most);
            if (take < 3) { for (size_t k = 0; k < take; ++k) runs.push_back({ value, 0, 0 }); }
            else if (value) runs.push_back({ 16, (uint8_t)(take - 3), 2 });
            else if (take < 11) runs.push_back({ 17, (uint8_t)(take - 3), 3 });
            else runs.push_back({ 18, (uint8_t)(take - 11), 7 });
            same -= take;
        }
    }
    return runs;
}

void put_tables(BitString &out, const Code &literals, const Code &distances) {
    std::vector<uint8_t> lengths = literals.bits;
    lengths.insert(lengths.end(), distances.bits.begin(), distances.bits.end());
    const std::vector<Run> runs = run_lengths(lengths);
    std::vector<uint32_t> count(LENGTHS, 0);
    for (const Run &r : runs) ++count[r.symbol];
    const Code code = make_code(count, MAX_LENGTH_BITS);
    out.put(LITERALS - 257, 5);
    out.put(DISTANCES - 1, 5);
    out.put(LENGTHS - 4, 4);
    for (uint8_t symbol : LENGTH_ORDER) out.put(code.bits[symbol], 3);
    for (const Run &r : runs) {
        out.put(code.word[r.symbol], code.bits[r.symbol]);
        if (r.extra_bits) out.put(r.extra, r.extra_bits);
    }
}

BitString huffman_block(const uint8_t *data, size_t from, size_t end, bool last) {
    const std::vector<Token> tokens = find_tokens(data, from, end);
    std::vector<uint32_t> literal_count(LITERALS, 0), distance_count(DISTANCES, 0);
    for (const Token &t : tokens) {
        if (!t.distance) { ++literal_count[t.value]; continue; }
        ++literal_count[257 + slot_of(LEN_BASE, t.value)];
        ++distance_count[slot_of(DIST_BASE, t.distance)];
    }
    ++literal_count[END_OF_BLOCK];
    const Code literals = make_code(literal_count, MAX_BITS), distances = make_code(distance_count, MAX_BITS);

    BitString out;
    out.put(last, 1);
    out.put(2, 2);
    put_tables(out, literals, distances);
    for (const Token &t : tokens) {
        if (!t.distance) { out.put(literals.word[t.value], literals.bits[t.value]); continue; }
        const int l = slot_of(LEN_BASE, t.value), d = slot_of(DIST_BASE, t.distance);
        out.put(literals.word[257 + l], literals.bits[257 + l]);
        out.put((uint32_t)(t.value - LEN_BASE[l]), LEN_EXTRA[l]);
        out.put(distances.word[d], distances.bits[d]);
        out.put((uint32_t)(t.distance - DIST_BASE[d]), DIST_EXTRA[d]);
    }
    out.put(literals.word[END_OF_BLOCK], literals.bits[END_OF_BLOCK]);
    return out;
}

/* A stored block starts on a byte boundary, so it needs the finished stream. */
void put_stored(BitString &out, const uint8_t *data, size_t from, size_t end, bool last) {
    const size_t LONGEST = 65535;
    do {
        const size_t size = std::min(LONGEST, end - from);
        out.put(last && from + size == end, 1);
        out.put(0, 2);
        out.align();
        out.put((uint32_t)size, 16);
        out.put((uint32_t)size ^ 0xFFFFu, 16);
        out.bytes().insert(out.bytes().end(), data + from, data + from + size);
        from += size;
    } while (from < end);
}

uint32_t adler32(const uint8_t *data, size_t size) {
    const uint32_t MOD = 65521;
    const size_t SAFE = 5552;      /* additions before b can overflow */
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; ) {
        for (const size_t stop = std::min(size, i + SAFE); i < stop; ++i) { a += data[i]; b += a; }
        a %= MOD;
        b %= MOD;
    }
    return b << 16 | a;
}

} // namespace

std::vector<uint8_t> zlib_compress(const uint8_t *data, size_t size) {
    const size_t count = size ? (size + BLOCK - 1) / BLOCK : 1;
    std::vector<BitString> blocks(count);
    daipar::for_rows((int)count, [&](int i) {
        const size_t from = (size_t)i * BLOCK;
        blocks[i] = huffman_block(data, from, std::min(size, from + BLOCK), (size_t)i + 1 == count);
    }, 1);

    BitString out;
    out.put(0x78, 8);      /* deflate, 32 kB window */
    out.put(0x01, 8);
    for (size_t i = 0; i < count; ++i) {
        const size_t from = i * BLOCK, end = std::min(size, from + BLOCK);
        if (blocks[i].bytes().size() < end - from || !size) out.append(blocks[i]);
        else put_stored(out, data, from, end, i + 1 == count);
    }
    out.align();
    const uint32_t check = adler32(data, size);
    for (int shift = 24; shift >= 0; shift -= 8) out.put((check >> shift) & 0xFF, 8);
    return std::move(out.bytes());
}

} // namespace daiimg
