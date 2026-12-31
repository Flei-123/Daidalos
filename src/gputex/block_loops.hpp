// The sixteen pixels of a block, eight at a time.
#ifndef DAI_GPUTEX_BLOCK_LOOPS_HPP
#define DAI_GPUTEX_BLOCK_LOOPS_HPP

namespace gputex {

const int BLOCK_PIXELS = 16;

/* `value` and `work` are for one pixel. Without the pragmas the compiler writes the
 * sixteen steps out one by one instead of taking them in two vectors. */
template <class F> int total(F value) {
    int all = 0;
#pragma GCC unroll 1
    for (int i = 0; i < BLOCK_PIXELS; ++i) all += value(i);
    return all;
}
template <class F> void each(F work) {
#pragma GCC unroll 1
#pragma GCC ivdep
    for (int i = 0; i < BLOCK_PIXELS; ++i) work(i);
}

} // namespace gputex

#endif
