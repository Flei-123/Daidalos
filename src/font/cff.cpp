// Type 2 charstring interpreter (Adobe TN 5176 and 5177).
#include "cff.hpp"

#include <algorithm>
#include <cstring>

namespace daifont {
namespace {

const int DICT_CHARSTRINGS = 17, DICT_PRIVATE = 18, DICT_SUBRS = 19;
const int DICT_FD_ARRAY = 1236, DICT_FD_SELECT = 1237;    // two byte operators: 12 x = 1200 + x
const int MAX_SUBR_DEPTH = 10, MAX_STACK = 48;

CffIndex read_index(const Reader &r, size_t at) {
    CffIndex index;
    index.count = r.u16(at);
    index.end = at + 2;
    if (!index.count) return index;
    index.offset_size = r.u8(at + 2);
    index.offsets = at + 3;
    index.data = index.offsets + (size_t)(index.count + 1) * index.offset_size - 1;
    size_t last = 0;
    for (int i = 0; i < index.offset_size; ++i)
        last = last << 8 | r.u8(index.offsets + (size_t)index.count * index.offset_size + i);
    index.end = index.data + last;
    return index;
}

bool entry(const Reader &r, const CffIndex &index, uint32_t i, size_t *from, size_t *to) {
    if (i >= index.count) return false;
    size_t a = 0, b = 0;
    for (int k = 0; k < index.offset_size; ++k) {
        a = a << 8 | r.u8(index.offsets + (size_t)i * index.offset_size + k);
        b = b << 8 | r.u8(index.offsets + (size_t)(i + 1) * index.offset_size + k);
    }
    *from = index.data + a;
    *to = index.data + b;
    return b >= a && *to <= r.size;
}

// The operands in front of operator `wanted` of the DICT in [from, to).
std::vector<long> dict_values(const Reader &r, size_t from, size_t to, int wanted) {
    std::vector<long> operands;
    for (size_t p = from; p < to;) {
        const int b = r.u8(p++);
        if (b <= 21) {
            const int op = b == 12 ? 1200 + r.u8(p++) : b;
            if (op == wanted) return operands;
            operands.clear();
        } else if (b == 28) { operands.push_back(r.s16(p)); p += 2; }
        else if (b == 29) { operands.push_back((int32_t)r.u32(p)); p += 4; }
        else if (b == 30) {                     // a real number in nibbles; never an offset
            while (p < to && (r.u8(p) & 0x0F) != 0x0F && (r.u8(p) >> 4) != 0x0F) ++p;
            ++p;
            operands.push_back(0);
        } else if (b >= 32 && b <= 246) operands.push_back(b - 139);
        else if (b >= 247 && b <= 250) operands.push_back((b - 247) * 256 + r.u8(p++) + 108);
        else if (b >= 251 && b <= 254) operands.push_back(-(b - 251) * 256 - r.u8(p++) - 108);
    }
    return {};
}

CffIndex private_subrs(const Reader &r, size_t table, size_t from, size_t to) {
    const std::vector<long> priv = dict_values(r, from, to, DICT_PRIVATE);
    if (priv.size() != 2) return {};
    const size_t at = table + (size_t)priv[1];
    const std::vector<long> subrs = dict_values(r, at, at + (size_t)priv[0], DICT_SUBRS);
    return subrs.empty() ? CffIndex{} : read_index(r, at + (size_t)subrs[0]);
}

uint32_t font_dict_of(const Reader &r, size_t select, uint32_t gid) {
    if (!select) return 0;
    if (r.u8(select) == 0) return r.u8(select + 1 + gid);
    const uint32_t ranges = r.u16(select + 1);
    for (uint32_t i = 0; i < ranges; ++i) {
        const size_t range = select + 3 + (size_t)i * 3;
        if (gid >= r.u16(range) && gid < r.u16(range + 3)) return r.u8(range + 2);
    }
    return 0;
}

class Interpreter {
public:
    Interpreter(const Reader &r, const CffIndex &global, const CffIndex &local, std::vector<Contour> &out)
        : r_(r), global_(global), local_(local), out_(out) {}

    void run(size_t from, size_t to, int depth) {
        for (size_t p = from; p < to && !done_;) {
            const int b = r_.u8(p++);
            if (b == 28 || b >= 32) p = push_number(b, p);
            else if (b == 19 || b == 20) { count_stems(); p += (size_t)(stems_ + 7) / 8; }
            else if (b == 10 || b == 29) call(b == 10 ? local_ : global_, depth);
            else if (b == 11) return;
            else if (b == 12) flex(r_.u8(p++));
            else operate(b);
        }
    }

    void close() {
        if (contour_.pts.size() > 1) out_.push_back(contour_);
        contour_.pts.clear();
    }

private:
    size_t push_number(int b, size_t p) {
        float v;
        if (b == 28) { v = r_.s16(p); p += 2; }
        else if (b <= 246) v = (float)(b - 139);
        else if (b <= 250) v = (float)((b - 247) * 256 + r_.u8(p++) + 108);
        else if (b <= 254) v = (float)(-(b - 251) * 256 - r_.u8(p++) - 108);
        else { v = (float)((int32_t)r_.u32(p) / 65536.0); p += 4; }
        if (stack_.size() < MAX_STACK) stack_.push_back(v);
        return p;
    }

    void call(const CffIndex &subrs, int depth) {
        if (stack_.empty() || depth >= MAX_SUBR_DEPTH) return;
        // the number is stored with a bias so that small fonts need one byte only
        const int bias = subrs.count < 1240 ? 107 : subrs.count < 33900 ? 1131 : 32768;
        const int number = (int)stack_.back() + bias;
        stack_.pop_back();
        size_t from = 0, to = 0;
        if (number >= 0 && entry(r_, subrs, (uint32_t)number, &from, &to)) run(from, to, depth + 1);
    }

    void count_stems() {
        stems_ += (int)stack_.size() / 2;
        stack_.clear();
    }

    void move(float dx, float dy) {
        close();
        at_.x += dx;
        at_.y += dy;
        contour_.pts.push_back(at_);
    }

    void line(float dx, float dy) {
        at_.x += dx;
        at_.y += dy;
        contour_.pts.push_back(at_);
    }

    void curve(float ax, float ay, float bx, float by, float cx, float cy) {
        const Point a{ at_.x + ax, at_.y + ay, false }, b{ a.x + bx, a.y + by, false };
        const Point end{ b.x + cx, b.y + cy, true };
        flatten_cubic(contour_.pts, at_, a, b, end);
        at_ = end;
    }

    void curve_at(size_t i) { curve(stack_[i], stack_[i + 1], stack_[i + 2], stack_[i + 3], stack_[i + 4], stack_[i + 5]); }

    // A first move or endchar may carry the glyph's width below its operands; the
    // advance comes from hmtx, so it is only skipped, by reading from the top.
    float top(size_t below) const { return stack_.size() > below ? stack_[stack_.size() - 1 - below] : 0.0f; }

    void operate(int op) {
        const size_t n = stack_.size();
        switch (op) {
        case 1: case 3: case 18: case 23: count_stems(); return;
        case 21: move(top(1), top(0)); break;
        case 22: move(top(0), 0); break;
        case 4: move(0, top(0)); break;
        case 5: for (size_t i = 0; i + 1 < n; i += 2) line(stack_[i], stack_[i + 1]); break;
        case 6: case 7: alternating_lines(op == 6); break;
        case 8: for (size_t i = 0; i + 5 < n; i += 6) curve_at(i); break;
        case 24: curves_then_line(); break;
        case 25: lines_then_curve(); break;
        case 26: case 27: parallel_curves(op == 27); break;
        case 30: case 31: turning_curves(op == 31); break;
        case 14: close(); done_ = true; break;
        default: break;
        }
        stack_.clear();
    }

    void alternating_lines(bool horizontal) {
        for (size_t i = 0; i < stack_.size(); ++i, horizontal = !horizontal)
            line(horizontal ? stack_[i] : 0, horizontal ? 0 : stack_[i]);
    }

    void curves_then_line() {
        size_t i = 0;
        for (; i + 7 < stack_.size(); i += 6) curve_at(i);
        if (i + 1 < stack_.size()) line(stack_[i], stack_[i + 1]);
    }

    void lines_then_curve() {
        size_t i = 0;
        for (; i + 7 < stack_.size(); i += 2) line(stack_[i], stack_[i + 1]);
        if (i + 5 < stack_.size()) curve_at(i);
    }

    // hhcurveto / vvcurveto: every curve starts and ends in the same direction.
    void parallel_curves(bool horizontal) {
        size_t i = stack_.size() % 2;
        float side = i ? stack_[0] : 0;
        for (; i + 3 < stack_.size(); i += 4, side = 0) {
            const float *s = &stack_[i];
            if (horizontal) curve(s[0], side, s[1], s[2], s[3], 0);
            else curve(side, s[0], s[1], s[2], 0, s[3]);
        }
    }

    // hvcurveto / vhcurveto: the directions swap from curve to curve.
    void turning_curves(bool horizontal) {
        for (size_t i = 0; i + 3 < stack_.size(); i += 4, horizontal = !horizontal) {
            const float *s = &stack_[i];
            const float last = stack_.size() - i == 5 ? s[4] : 0;
            if (horizontal) curve(s[0], 0, s[1], s[2], last, s[3]);
            else curve(0, s[0], s[1], s[2], s[3], last);
        }
    }

    void flex(int op) {
        const std::vector<float> &s = stack_;
        if (op == 34 && s.size() >= 7) {                // hflex
            curve(s[0], 0, s[1], s[2], s[3], 0);
            curve(s[4], 0, s[5], -s[2], s[6], 0);
        } else if (op == 35 && s.size() >= 12) {        // flex
            curve_at(0);
            curve_at(6);
        } else if (op == 36 && s.size() >= 9) {         // hflex1
            curve(s[0], s[1], s[2], s[3], s[4], 0);
            curve(s[5], 0, s[6], s[7], s[8], -(s[1] + s[3] + s[7]));
        } else if (op == 37 && s.size() >= 11) {        // flex1
            float dx = 0, dy = 0;
            for (int i = 0; i < 5; ++i) { dx += s[i * 2]; dy += s[i * 2 + 1]; }
            const bool wide = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy);
            curve_at(0);
            curve(s[6], s[7], s[8], s[9], wide ? s[10] : -dx, wide ? -dy : s[10]);
        }
        stack_.clear();
    }

    const Reader &r_;
    const CffIndex &global_, &local_;
    std::vector<Contour> &out_;
    Contour contour_;
    Point at_{ 0, 0, true };
    std::vector<float> stack_;
    int stems_ = 0;
    bool done_ = false;
};

}  // namespace

bool cff_open(const Reader &r, size_t table, CffTable *out) {
    const CffIndex names = read_index(r, table + r.u8(table + 2));
    const CffIndex tops = read_index(r, names.end);
    const CffIndex strings = read_index(r, tops.end);
    out->global_subrs = read_index(r, strings.end);
    size_t from = 0, to = 0;
    if (!entry(r, tops, 0, &from, &to)) return false;
    const std::vector<long> glyphs = dict_values(r, from, to, DICT_CHARSTRINGS);
    if (glyphs.empty()) return false;
    out->charstrings = read_index(r, table + (size_t)glyphs[0]);
    const std::vector<long> array = dict_values(r, from, to, DICT_FD_ARRAY);
    const std::vector<long> select = dict_values(r, from, to, DICT_FD_SELECT);
    if (array.empty() || select.empty()) {
        out->local_subrs = { private_subrs(r, table, from, to) };
        return true;
    }
    out->fd_select = table + (size_t)select[0];
    const CffIndex dicts = read_index(r, table + (size_t)array[0]);
    for (uint32_t i = 0; i < dicts.count && entry(r, dicts, i, &from, &to); ++i)
        out->local_subrs.push_back(private_subrs(r, table, from, to));
    return !out->local_subrs.empty();
}

bool cff_contours(const Reader &r, const CffTable &cff, uint32_t gid, std::vector<Contour> &out) {
    size_t from = 0, to = 0;
    const uint32_t dict = font_dict_of(r, cff.fd_select, gid);
    if (dict >= cff.local_subrs.size() || !entry(r, cff.charstrings, gid, &from, &to)) return false;
    Interpreter interpreter(r, cff.global_subrs, cff.local_subrs[dict], out);
    interpreter.run(from, to, 0);
    interpreter.close();
    return true;
}

}  // namespace daifont
