#ifndef DAI_STORE_HOST_INL
#define DAI_STORE_HOST_INL

#include "dai_script.h"
#include <cstdio>
#include <string>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

struct dai_store_dir {
    std::string dir;
};

static std::string dai_store_dir_file(const dai_store_dir *d, const char *key, const char *ext) {
    return d->dir + "/" + key + ext;
}

static int dai_store_dir_mkdirs(const std::string &dir) {
    std::string cur;
    for (size_t i = 0; i <= dir.size(); ++i) {
        if (i == dir.size() || dir[i] == '/' || dir[i] == '\\') {
            if (!cur.empty() && cur != "." && !(cur.size() == 2 && cur[1] == ':')) {
#ifdef _WIN32
                _mkdir(cur.c_str());
#else
                mkdir(cur.c_str(), 0755);
#endif
            }
        }
        if (i < dir.size()) cur += dir[i];
    }
    struct stat st;
    return stat(dir.c_str(), &st) == 0 && (st.st_mode & S_IFDIR) ? 1 : 0;
}

static int dai_store_dir_read(const char *key, char *out, size_t cap, void *user) {
    const dai_store_dir *d = (const dai_store_dir *)user;
    if (!d || d->dir.empty() || !key) return -1;
    std::FILE *f = std::fopen(dai_store_dir_file(d, key, ".sav").c_str(), "rb");
    if (!f) return -1;
    std::fseek(f, 0, SEEK_END);
    long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (n < 0) { std::fclose(f); return -1; }
    size_t want = (size_t)n < cap ? (size_t)n : cap;
    size_t got = want ? std::fread(out, 1, want, f) : 0;
    std::fclose(f);
    if (got != want) return -1;
    return (int)n;
}

static int dai_store_dir_write(const char *key, const char *value, size_t len, void *user) {
    const dai_store_dir *d = (const dai_store_dir *)user;
    if (!d || d->dir.empty() || !key || (!value && len)) return 0;
    if (!dai_store_dir_mkdirs(d->dir)) return 0;
    std::string tmp = dai_store_dir_file(d, key, ".tmp");
    std::string dst = dai_store_dir_file(d, key, ".sav");
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return 0;
    bool ok = len == 0 || std::fwrite(value, 1, len, f) == len;
    ok = std::fflush(f) == 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    if (!ok) { std::remove(tmp.c_str()); return 0; }
#ifdef _WIN32
    std::remove(dst.c_str());
#endif
    if (std::rename(tmp.c_str(), dst.c_str()) != 0) { std::remove(tmp.c_str()); return 0; }
    return 1;
}

static int dai_store_dir_remove(const char *key, void *user) {
    const dai_store_dir *d = (const dai_store_dir *)user;
    if (!d || d->dir.empty() || !key) return 0;
    return std::remove(dai_store_dir_file(d, key, ".sav").c_str()) == 0 ? 1 : 0;
}

static dai_script_store_host dai_store_dir_host(dai_store_dir *d) {
    dai_script_store_host h{};
    h.read = dai_store_dir_read;
    h.write = dai_store_dir_write;
    h.remove = dai_store_dir_remove;
    h.user = d;
    return h;
}

#endif
