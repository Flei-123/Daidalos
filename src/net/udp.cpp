// Non-blocking UDP on POSIX sockets and Winsock.
#include "transport.hpp"

#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace dainet {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
using Length = int;
const Socket NO_SOCKET = INVALID_SOCKET;
void close_socket(Socket s) { closesocket(s); }

bool start_sockets() {
    static const bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return started;
}

bool set_non_blocking(Socket s) {
    u_long on = 1;
    if (ioctlsocket(s, FIONBIO, &on) != 0) return false;
    // Without this a datagram to a closed port makes the NEXT receive fail
    // (WSAECONNRESET), and one peer that left would stall all the others.
    BOOL report = FALSE;
    DWORD bytes = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &report, sizeof(report), nullptr, 0, &bytes, nullptr, nullptr);
    return true;
}
#else
using Socket = int;
using Length = socklen_t;
const Socket NO_SOCKET = -1;
void close_socket(Socket s) { ::close(s); }
bool start_sockets() { return true; }
bool set_non_blocking(Socket s) { return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK) == 0; }
#endif

sockaddr_in native(uint32_t ip, uint16_t port) {
    sockaddr_in out{};
    out.sin_family = AF_INET;
    out.sin_addr.s_addr = htonl(ip);
    out.sin_port = htons(port);
    return out;
}

class Udp : public Transport {
public:
    Udp(Socket socket, uint16_t port) : socket_(socket), port_(port) {}
    ~Udp() override { close_socket(socket_); }

    void send(const Address &to, const std::vector<uint8_t> &bytes) override {
        const sockaddr_in target = native(to.ip, to.port);
        // A datagram that cannot leave is a lost one; the protocol resends.
        sendto(socket_, (const char *)bytes.data(), (int)bytes.size(), 0, (const sockaddr *)&target, sizeof(target));
    }

    bool receive(double, Datagram *out) override {
        uint8_t buffer[MAX_DATAGRAM + 1];
        sockaddr_in from{};
        Length length = sizeof(from);
        const int got = (int)recvfrom(socket_, (char *)buffer, (int)sizeof(buffer), 0, (sockaddr *)&from, &length);
        if (got < 0) return false;
        // Too long is nothing of ours: hand on an empty one, it is ignored.
        out->bytes.assign(buffer, buffer + ((size_t)got > MAX_DATAGRAM ? 0 : got));
        out->from = Address{ ntohl(from.sin_addr.s_addr), ntohs(from.sin_port) };
        return true;
    }

    uint16_t port() const override { return port_; }

private:
    Socket socket_;
    uint16_t port_;
};

bool bind_port(Socket s, uint16_t port, uint16_t *bound) {
    sockaddr_in local = native(INADDR_ANY, port);
    if (bind(s, (const sockaddr *)&local, sizeof(local)) != 0) return false;
    Length length = sizeof(local);
    if (getsockname(s, (sockaddr *)&local, &length) != 0) return false;
    *bound = ntohs(local.sin_port);
    return true;
}

}  // namespace

bool parse_address(const std::string &text, uint16_t default_port, Address *out) {
    unsigned a, b, c, d, port = default_port;
    char tail = 0;
    const int got = std::sscanf(text.c_str(), "%3u.%3u.%3u.%3u:%5u%c", &a, &b, &c, &d, &port, &tail);
    const bool shaped = got == 5 || (got == 4 && text.find(':') == std::string::npos);
    if (!shaped || a > 255 || b > 255 || c > 255 || d > 255 || port == 0 || port > 65535) return false;
    out->ip = (a << 24) | (b << 16) | (c << 8) | d;
    out->port = (uint16_t)port;
    return true;
}

std::unique_ptr<Transport> open_udp(uint16_t first_port, int count, std::string *error) {
    if (!start_sockets()) {
        if (error) *error = "the network could not be started";
        return nullptr;
    }
    const Socket s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == NO_SOCKET) {
        if (error) *error = "no UDP socket";
        return nullptr;
    }
    const int on = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&on, sizeof(on));
    uint16_t bound = 0;
    bool ok = false;
    for (int i = 0; !ok && i < (count > 0 ? count : 1); ++i)
        ok = bind_port(s, count > 0 ? (uint16_t)(first_port + i) : 0, &bound);
    if (!ok || !set_non_blocking(s)) {
        close_socket(s);
        if (error) *error = "no free UDP port";
        return nullptr;
    }
    return std::unique_ptr<Transport>(new Udp(s, bound));
}

}  // namespace dainet
