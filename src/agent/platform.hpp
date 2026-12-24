// The few things the agent tool needs from the operating system that Linux and
// Windows spell differently.
#ifndef DAI_AGENT_PLATFORM_HPP
#define DAI_AGENT_PLATFORM_HPP

#include <cstddef>
#include <cstdio>
#include <string>

namespace daiagent {

// A new, empty folder in the system's temporary folder; "" when there is none.
std::string make_temp_dir(const std::string &prefix);
double resident_mb();                   // memory of this process
// A binary scratch file that is gone when it is closed; null on failure.
FILE *open_scratch_file();
// Reads at `offset` without moving the position others write at.
long read_at(FILE *file, char *out, size_t length, long offset);

}  // namespace daiagent

#endif
