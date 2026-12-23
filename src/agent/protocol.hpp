// Requests in, JSON lines out. stdout belongs to the answers alone: whatever
// scripts and libraries print is captured and handed back inside them.
#ifndef DAI_AGENT_PROTOCOL_HPP
#define DAI_AGENT_PROTOCOL_HPP

#include "registry.hpp"

#include <cstdio>
#include <string>

namespace daiagent {

// Takes over file descriptor 1. Call once, before anything prints.
bool open_protocol();
// Sends one answer; `id` is echoed when the request had one.
void reply(const Result &result, const daijson::Value *id, bool with_log);
// Raw text to the real stdout (help, docs).
void print_out(const std::string &text);
// One `{"cmd":..., "args":{...}, "id":..., "verbose":...}` line.
bool serve_line(const std::string &line);

}  // namespace daiagent

#endif
