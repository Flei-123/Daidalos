// Where the game loop drives the co-op room (game_net.cpp).
#ifndef DAI_GAME_NET_HPP
#define DAI_GAME_NET_HPP

namespace daigame {

// Lives for one tick, however it ends (paused, hit stop): receives before the
// behaviours run, sends what they made of it.
struct NetTick {
    NetTick();
    ~NetTick();
};
void close_net();

}  // namespace daigame

#endif
