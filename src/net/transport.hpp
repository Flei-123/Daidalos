// Datagrams between peers. A relay for the internet would be one more
// Transport: the session only ever talks to this interface.
#ifndef DAI_NET_TRANSPORT_HPP
#define DAI_NET_TRANSPORT_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dainet {

// IPv4, host byte order.
struct Address {
    uint32_t ip = 0;
    uint16_t port = 0;
    bool operator==(const Address &o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Address &o) const { return !(*this == o); }
};

// "a.b.c.d" or "a.b.c.d:port"; false for anything else.
bool parse_address(const std::string &text, uint16_t default_port, Address *out);

const size_t MAX_DATAGRAM = 1200;       // stays under every common path MTU

struct Datagram {
    Address from;
    std::vector<uint8_t> bytes;
};

class Transport {
public:
    virtual ~Transport() = default;
    virtual void send(const Address &to, const std::vector<uint8_t> &bytes) = 0;
    // One waiting datagram, or false. `now` is the session clock in seconds.
    virtual bool receive(double now, Datagram *out) = 0;
    virtual uint16_t port() const = 0;
};

// The first free port of [first_port, first_port + count); count 0 binds any port.
std::unique_ptr<Transport> open_udp(uint16_t first_port, int count, std::string *error);

// A bad line on purpose, for tests: seconds of delay and of jitter (+-), and the
// share of datagrams lost (0..1). Applied to what arrives.
struct Line {
    double delay = 0, jitter = 0, loss = 0;
    uint32_t seed = 1;
    bool clean() const { return delay <= 0 && jitter <= 0 && loss <= 0; }
};
std::unique_ptr<Transport> with_line(std::unique_ptr<Transport> inner, const Line &line);

}  // namespace dainet

#endif
