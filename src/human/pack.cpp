#include "pack.hpp"

#include <algorithm>
#include <cstring>

namespace daihuman {

namespace {

const uint32_t MAGIC = 0x4b504844;     /* DHPK */
const uint32_t VERSION = 1;

class Writer {
public:
    Bytes out;
    void raw(const void *data, size_t size) {
        const uint8_t *p = static_cast<const uint8_t *>(data);
        out.insert(out.end(), p, p + size);
    }
    void number(uint32_t v) { raw(&v, sizeof v); }
    void text(const std::string &s) { number(uint32_t(s.size())); raw(s.data(), s.size()); }
    template <class T> void list(const std::vector<T> &items) {
        number(uint32_t(items.size()));
        raw(items.data(), items.size() * sizeof(T));
    }
};

/* A cache file may be cut off or old: every length is checked against what is left. */
class Reader {
public:
    explicit Reader(const Bytes &file) : at_(file.data()), end_(file.data() + file.size()) {}
    bool ok() const { return ok_; }
    bool raw(void *data, size_t size) {
        ok_ = ok_ && size <= size_t(end_ - at_);
        if (!ok_) return false;
        if (size) std::memcpy(data, at_, size);
        at_ += size;
        return true;
    }
    uint32_t number() { uint32_t v = 0; raw(&v, sizeof v); return v; }
    std::string text() {
        std::string s;
        if (reserve(number(), 1, &s)) raw(&s[0], s.size());
        return s;
    }
    template <class T> void list(std::vector<T> *out) {
        if (reserve(number(), sizeof(T), out)) raw(out->data(), out->size() * sizeof(T));
    }

private:
    template <class C> bool reserve(uint32_t count, size_t each, C *out) {
        ok_ = ok_ && count <= size_t(end_ - at_) / each;
        if (ok_) out->resize(count);
        return ok_;
    }
    const uint8_t *at_, *end_;
    bool ok_ = true;
};

template <class T> void write_table(Writer &w, const std::map<std::string, std::vector<T>> &table) {
    w.number(uint32_t(table.size()));
    for (const auto &entry : table) { w.text(entry.first); w.list(entry.second); }
}

template <class T> void read_table(Reader &r, std::map<std::string, std::vector<T>> *table) {
    for (uint32_t left = r.number(); left && r.ok(); --left) {
        const std::string name = r.text();
        r.list(&(*table)[name]);
    }
}

} // namespace

const Shape *Pack::shape(const std::string &name) const {
    const auto found = std::lower_bound(shapes.begin(), shapes.end(), name,
                                        [](const Shape &s, const std::string &n) { return s.name < n; });
    return found != shapes.end() && found->name == name ? &*found : nullptr;
}

Bytes write_pack(const Pack &pack) {
    Writer w;
    w.number(MAGIC);
    w.number(VERSION);
    w.list(pack.points);
    w.list(pack.uvs);
    write_table(w, pack.groups);
    write_table(w, pack.bones);
    w.number(uint32_t(pack.shapes.size()));
    for (const Shape &s : pack.shapes) {
        w.text(s.name);
        w.raw(&s.step, sizeof s.step);
        w.list(s.vertex);
        w.list(s.move);
    }
    return w.out;
}

bool read_pack(const Bytes &file, Pack *out) {
    Reader r(file);
    if (r.number() != MAGIC || r.number() != VERSION) return false;
    r.list(&out->points);
    r.list(&out->uvs);
    read_table(r, &out->groups);
    read_table(r, &out->bones);
    for (uint32_t left = r.number(); left && r.ok(); --left) {
        out->shapes.emplace_back();
        Shape &s = out->shapes.back();
        s.name = r.text();
        r.raw(&s.step, sizeof s.step);
        r.list(&s.vertex);
        r.list(&s.move);
        if (s.move.size() != s.vertex.size() * 3) return false;
    }
    return r.ok();
}

} // namespace daihuman
