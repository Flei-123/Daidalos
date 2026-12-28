// Style sheet: rules, variables and the cascade.
#include "style.hpp"

#include <algorithm>
#include <cctype>

namespace daiui {
namespace {

std::string trim(const std::string &s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string strip_comments(const std::string &in) {
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        if (in.compare(i, 2, "/*") != 0) { out += in[i]; continue; }
        const size_t end = in.find("*/", i + 2);
        const size_t stop = end == std::string::npos ? in.size() : end + 2;
        // line numbers of errors stay right
        out.append((size_t)std::count(in.begin() + (long)i, in.begin() + (long)stop, '\n'), '\n');
        i = stop - 1;
    }
    return out;
}

unsigned state_of(const std::string &name) {
    static const struct { const char *name; State bit; } STATES[] = {
        { "hover", HOVER }, { "active", ACTIVE }, { "focus", FOCUS }, { "disabled", DISABLED }, { "selected", SELECTED },
    };
    for (const auto &s : STATES)
        if (name == s.name) return s.bit;
    return 0;
}

// `button.primary:focus`, `#id`, `.class`, `*`
bool parse_selector(const std::string &text, Selector *out) {
    Selector sel;
    size_t i = 0;
    auto name = [&]() {
        const size_t from = i;
        while (i < text.size() && (std::isalnum((unsigned char)text[i]) || text[i] == '-' || text[i] == '_')) ++i;
        return text.substr(from, i - from);
    };
    if (text == "*") { *out = sel; return true; }
    sel.kind = name();
    while (i < text.size()) {
        const char mark = text[i++];
        const std::string word = name();
        if (word.empty()) return false;
        if (mark == '.') sel.classes.push_back(word);
        else if (mark == '#') sel.id = word;
        else if (mark == ':' && state_of(word)) sel.states |= state_of(word);
        else return false;
    }
    *out = sel;
    return !text.empty();
}

}  // namespace

int Selector::specificity() const {
    int bits = 0;
    for (unsigned s = states; s; s >>= 1) bits += (int)(s & 1);
    return (id.empty() ? 0 : 10000) + 100 * ((int)classes.size() + bits) + (kind.empty() ? 0 : 1);
}

bool Selector::matches(const std::string &k, const std::string &i, const std::vector<std::string> &c,
                       unsigned s) const {
    if (!kind.empty() && kind != k) return false;
    if (!id.empty() && id != i) return false;
    if ((states & s) != states) return false;
    for (const std::string &name : classes)
        if (std::find(c.begin(), c.end(), name) == c.end()) return false;
    return true;
}

void Sheet::clear() {
    rules_.clear();
    variables_.clear();
}

std::string Sheet::expand(const std::string &value) const {
    std::string out = value;
    // bounded: a variable that names itself must not hang the load
    for (int pass = 0; pass < 8; ++pass) {
        const size_t at = out.find("var(--");
        if (at == std::string::npos) break;
        size_t end = at + 4;
        for (int depth = 1; end < out.size(); ++end) {
            depth += out[end] == '(' ? 1 : out[end] == ')' ? -1 : 0;
            if (!depth) break;
        }
        const std::string inner = out.substr(at + 6, end - at - 6);
        const size_t comma = inner.find(',');
        const auto found = variables_.find(trim(inner.substr(0, comma)));
        const std::string with = found != variables_.end() ? found->second
                               : comma == std::string::npos ? std::string() : trim(inner.substr(comma + 1));
        out.replace(at, end - at + 1, with);
    }
    return out;
}

bool Sheet::add(const std::string &input, std::string *error) {
    const std::string text = strip_comments(input);
    bool ok = true;
    auto fail = [&](size_t at, const std::string &why) {
        if (ok && error)
            *error = "line " + std::to_string(1 + std::count(text.begin(), text.begin() + (long)at, '\n')) + ": " + why;
        ok = false;
    };
    for (size_t at = 0; at < text.size();) {
        const size_t open = text.find('{', at), close = open == std::string::npos ? open : text.find('}', open);
        if (close == std::string::npos) {
            if (!trim(text.substr(at)).empty()) fail(at, "rule without { }");
            break;
        }
        std::vector<Declaration> declarations;
        const std::string body = text.substr(open + 1, close - open - 1);
        const bool root = trim(text.substr(at, open - at)) == ":root";
        for (size_t from = 0; from < body.size();) {
            const size_t semi = std::min(body.find(';', from), body.size());
            const std::string line = trim(body.substr(from, semi - from));
            from = semi + 1;
            if (line.empty()) continue;
            const size_t colon = line.find(':');
            if (colon == std::string::npos) { fail(open, "no ':' in '" + line + "'"); continue; }
            const std::string property = trim(line.substr(0, colon)), value = trim(line.substr(colon + 1));
            if (property.compare(0, 2, "--") == 0) { variables_[property.substr(2)] = expand(value); continue; }
            Style probe;
            if (root || !apply_declaration(probe, property, expand(value))) {
                fail(open, "unknown property or value '" + line + "'");
                continue;
            }
            declarations.push_back({ property, value });
        }
        std::string selectors = text.substr(at, open - at);
        for (size_t from = 0; !root && from <= selectors.size();) {
            const size_t comma = std::min(selectors.find(',', from), selectors.size());
            Selector sel;
            if (parse_selector(trim(selectors.substr(from, comma - from)), &sel)) rules_.push_back({ sel, declarations });
            else fail(at, "selector not supported '" + trim(selectors.substr(from, comma - from)) + "'");
            from = comma + 1;
        }
        at = close + 1;
    }
    return ok;
}

Style Sheet::resolve(const std::string &kind, const std::string &id, const std::vector<std::string> &classes,
                     unsigned states, const Style &parent) const {
    Style style;
    // what text inherits, as in CSS
    style.color = parent.color;
    style.font_size = parent.font_size;
    style.font = parent.font;
    style.bold = parent.bold;
    style.line_height = parent.line_height;
    style.text_align = parent.text_align;
    style.text_shadow = parent.text_shadow;
    style.accent = parent.accent;
    std::vector<const Rule *> matching;
    for (const Rule &rule : rules_)
        if (rule.selector.matches(kind, id, classes, states)) matching.push_back(&rule);
    // stable: a later rule wins a tie
    std::stable_sort(matching.begin(), matching.end(), [](const Rule *a, const Rule *b) {
        return a->selector.specificity() < b->selector.specificity();
    });
    for (const Rule *rule : matching)
        for (const Declaration &d : rule->declarations) apply_declaration(style, d.property, expand(d.value));
    return style;
}

}  // namespace daiui
