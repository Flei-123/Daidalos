#include "lobby.hpp"

#include "protocol.hpp"

#include <cctype>
#include <cstring>
#include <random>

namespace dainet {
namespace {

// Without 0/O and 1/I: codes are read aloud and typed.
const char ALPHABET[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
const uint32_t BROADCAST_IP = 0xFFFFFFFFu;
const uint32_t LOOPBACK_IP = 0x7F000001u;

}  // namespace

std::string make_code() {
    std::random_device random;
    std::string code;
    for (size_t i = 0; i < CODE_LENGTH; ++i) code += ALPHABET[random() % (sizeof(ALPHABET) - 1)];
    return code;
}

std::string normalise_code(const std::string &typed) {
    std::string code;
    for (char c : typed) {
        if (c == ' ' || c == '-') continue;
        const char upper = (char)std::toupper((unsigned char)c);
        if (!upper || !std::strchr(ALPHABET, upper)) return std::string();
        code += upper;
    }
    return code.size() == CODE_LENGTH ? code : std::string();
}

std::vector<Address> join_targets(const std::string &address, uint16_t port) {
    std::vector<Address> out;
    if (!address.empty()) {
        Address direct;
        if (parse_address(address, port, &direct)) out.push_back(direct);
        return out;
    }
    for (int i = 0; i < LOBBY_PORTS; ++i) {
        out.push_back(Address{ BROADCAST_IP, (uint16_t)(port + i) });
        out.push_back(Address{ LOOPBACK_IP, (uint16_t)(port + i) });
    }
    return out;
}

}  // namespace dainet
