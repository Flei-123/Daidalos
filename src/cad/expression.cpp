#include "expression.hpp"

#include "geometry.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>

namespace daicad {
namespace {

const int MAX_NESTING = 64;

struct Function {
    const char *name;
    int arguments;
    double (*apply)(const double *);
};

double degrees_of(double rad) { return rad * 180.0 / PI; }

const Function FUNCTIONS[] = {
    { "sin", 1, [](const double *a) { return std::sin(radians(a[0])); } },
    { "cos", 1, [](const double *a) { return std::cos(radians(a[0])); } },
    { "tan", 1, [](const double *a) { return std::tan(radians(a[0])); } },
    { "asin", 1, [](const double *a) { return degrees_of(std::asin(a[0])); } },
    { "acos", 1, [](const double *a) { return degrees_of(std::acos(a[0])); } },
    { "atan", 1, [](const double *a) { return degrees_of(std::atan(a[0])); } },
    { "atan2", 2, [](const double *a) { return degrees_of(std::atan2(a[0], a[1])); } },
    { "sqrt", 1, [](const double *a) { return std::sqrt(a[0]); } },
    { "abs", 1, [](const double *a) { return std::fabs(a[0]); } },
    { "floor", 1, [](const double *a) { return std::floor(a[0]); } },
    { "ceil", 1, [](const double *a) { return std::ceil(a[0]); } },
    { "round", 1, [](const double *a) { return std::round(a[0]); } },
    { "min", 2, [](const double *a) { return std::min(a[0], a[1]); } },
    { "max", 2, [](const double *a) { return std::max(a[0], a[1]); } },
};

class Parser {
public:
    Parser(const std::string &text, const Lookup &lookup) : at_(text.c_str()), lookup_(lookup) {}

    bool run(double *out, std::string *error) {
        const double value = sum();
        skip();
        if (error_.empty() && *at_) fail(std::string("unexpected '") + at_ + "'");
        if (error_.empty() && !std::isfinite(value)) fail("the result is not a number");
        if (!error_.empty()) { *error = error_; return false; }
        *out = value;
        return true;
    }

private:
    void fail(const std::string &what) { if (error_.empty()) error_ = what; }
    void skip() { while (std::isspace((unsigned char)*at_)) ++at_; }
    bool take(char c) {
        skip();
        if (*at_ != c) return false;
        ++at_;
        return true;
    }

    double sum() {
        if (++depth_ > MAX_NESTING) { fail("nested too deeply"); return 0; }
        double value = product();
        while (error_.empty()) {
            if (take('+')) value += product();
            else if (take('-')) value -= product();
            else break;
        }
        --depth_;
        return value;
    }

    double product() {
        double value = signed_power();
        while (error_.empty()) {
            if (take('*')) value *= signed_power();
            else if (take('/')) value /= signed_power();
            else break;
        }
        return value;
    }

    double signed_power() {
        if (take('-')) return -signed_power();
        const double base = atom();
        return take('^') ? std::pow(base, signed_power()) : base;
    }

    double atom() {
        skip();
        if (take('(')) {
            const double value = sum();
            if (!take(')')) fail("missing ')'");
            return value;
        }
        if (std::isdigit((unsigned char)*at_) || *at_ == '.') {
            char *end = nullptr;
            const double value = std::strtod(at_, &end);
            at_ = end;
            return value;
        }
        return named();
    }

    double named() {
        std::string name;
        while (std::isalnum((unsigned char)*at_) || *at_ == '_') name += *at_++;
        if (name.empty()) { fail(*at_ ? std::string("unexpected '") + at_ + "'" : "the formula ends early"); return 0; }
        if (take('(')) return call(name);
        if (name == "pi") return PI;
        double value = 0;
        std::string why;
        if (!lookup_(name, &value, &why)) fail(why);
        return value;
    }

    double call(const std::string &name) {
        for (const Function &f : FUNCTIONS) {
            if (name != f.name) continue;
            std::vector<double> arguments;
            do arguments.push_back(sum()); while (take(','));
            if (!take(')')) fail("missing ')'");
            if ((int)arguments.size() != f.arguments) { fail(name + "() takes " + std::to_string(f.arguments)); return 0; }
            return f.apply(arguments.data());
        }
        fail("unknown function " + name);
        return 0;
    }

    const char *at_;
    const Lookup &lookup_;
    std::string error_;
    int depth_ = 0;
};

}  // namespace

bool evaluate(const std::string &text, const Lookup &lookup, double *out, std::string *error) {
    return Parser(text, lookup).run(out, error);
}

}  // namespace daicad
