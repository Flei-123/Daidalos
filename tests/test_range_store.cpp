// Daidalos - the CPU copy of the card's geometry grows without moving what it holds
// (src/dai_range_store.hpp): copying it all cost a picture of 150 ms while a scene loaded.
//
//   ./build/test_range_store

#include "dai_range_store.hpp"

#include <cstdio>
#include <numeric>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const size_t RANGES = 500;

size_t length_of(size_t range) { return 1 + range % 7 * 100; }

void what_is_stored_never_moves() {
    dai::RangeStore<int> store;
    std::vector<size_t> starts;
    std::vector<const int *> places;
    for (size_t i = 0; i < RANGES; ++i) {
        starts.push_back(store.size());
        store.append(length_of(i));
        int *range = store.at(starts.back());
        std::iota(range, range + length_of(i), (int)i);
        places.push_back(range);
    }
    size_t moved = 0, wrong = 0;
    for (size_t i = 0; i < RANGES; ++i) {
        const int *range = store.at(starts[i]);
        moved += range != places[i];
        wrong += range[0] != (int)i || range[length_of(i) - 1] != (int)(i + length_of(i) - 1);
    }
    CHECK(!moved, "%zu of %zu ranges moved while the store grew", moved, RANGES);
    CHECK(!wrong, "%zu ranges lost their content", wrong);
}

void dropping_the_last_gives_its_room_back() {
    dai::RangeStore<int> store;
    store.append(3);
    store.append(5);
    store.drop_last();
    CHECK(store.size() == 3, "size %zu after dropping", store.size());
    store.append(2);
    store.at(3)[1] = 7;
    CHECK(store.size() == 5 && store.at(3)[1] == 7, "the range after a dropped one is wrong");
}

}  // namespace

int main() {
    what_is_stored_never_moves();
    dropping_the_last_gives_its_room_back();
    std::printf("range store: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
