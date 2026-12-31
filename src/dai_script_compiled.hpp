// JavaScript that every script runs (the prelude, the kit parts) is compiled once per process;
// each script reads the bytecode, which costs a fraction of parsing the text again.
#ifndef DAI_SCRIPT_COMPILED_HPP
#define DAI_SCRIPT_COMPILED_HPP

#include "quickjs.h"

#include <cstdint>
#include <mutex>
#include <vector>

struct CompiledSource {
    const char *source;
    const char *name;           // what a stack trace calls it
    std::once_flag once;
    std::vector<uint8_t> bytecode;
};

// Evaluates it in `ctx` as a global script; an exception value on failure.
JSValue eval_compiled(JSContext *ctx, CompiledSource &what);

#endif
