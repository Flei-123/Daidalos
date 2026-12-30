// Lobby codes and how a code finds its host. In a LAN the guest asks everybody;
// no server is involved.
#ifndef DAI_NET_LOBBY_HPP
#define DAI_NET_LOBBY_HPP

#include "transport.hpp"

#include <string>
#include <vector>

namespace dainet {

const uint16_t LOBBY_PORT = 47810;
const int LOBBY_PORTS = 8;          // hosts that can share one machine

std::string make_code();            // CODE_LENGTH letters and digits
// Upper case, without spaces and dashes; "" when it cannot be a code.
std::string normalise_code(const std::string &typed);
// Where a JOIN goes: `address` when given, else the whole LAN and this machine.
// Empty: the address cannot be read.
std::vector<Address> join_targets(const std::string &address, uint16_t port);

}  // namespace dainet

#endif
