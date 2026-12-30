// Environment variables for tests, the one way on Linux and Windows
// (tools/check_test_env.py keeps it the only one).
#ifndef DAI_TESTS_ENV_HPP
#define DAI_TESTS_ENV_HPP

#include <cstdlib>

inline void set_env(const char *name, const char *value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

inline void unset_env(const char *name) {
#ifdef _WIN32
    _putenv_s(name, "");          // the CRT removes a variable that is set to nothing
#else
    unsetenv(name);
#endif
}

#endif
