#include "constraints.hpp"

#include "constraint_kinds.hpp"

namespace daicad {
namespace {

std::string name_at(const Value *list, size_t i) {
    const Value *v = list->at(i);
    return v ? v->string() : "";
}

class Reader {
public:
    Reader(Recipe &recipe, const std::string &where) : recipe_(recipe), where_(where) {}

    bool entities(const Value *sketch) {
        return points(sketch->get("points")) && lines(sketch->get("lines")) && arcs(sketch->get("arcs")) &&
               circles(sketch->get("circles"));
    }

    bool constraints(const Value *list) {
        for (size_t i = 0; list && i < list->size(); ++i) {
            const std::string at = where_ + ".constraints[" + std::to_string(i) + "]";
            Residuals one;
            if (!constraint(list->at(i), at, one)) return false;
            add(one, at);
        }
        return true;
    }

    bool solve_all(int *freedom) {
        for (const auto &entry : data.circles) {
            const CircleRef &c = entry.second;
            if (c.radius >= 0) continue;
            add([this, c](const std::vector<double> &x, std::vector<double> &r) {
                r.push_back(length2(data.point(x, c.to) - data.point(x, c.centre)) - data.radius(x, c));
            }, where_ + ".arcs." + entry.first);
        }
        solved = data.guess;
        const Residuals all = [this](const std::vector<double> &x, std::vector<double> &r) {
            r.clear();
            for (const Residuals &e : equations_) e(x, r);
        };
        const Solution result = solve(all, solved);
        *freedom = result.freedom;
        if (result.met) return true;
        return recipe_.fail(origin_of(result.worst_equation),
                            "the constraints cannot all be met (off by " + std::to_string(result.worst) + ")");
    }

    void edges(const Value *sketch, std::vector<Segment> &segments, std::vector<Loop> &loops) const {
        std::map<std::string, bool> construction;
        const Value *list = sketch->get("construction");
        for (size_t i = 0; list && i < list->size(); ++i) construction[name_at(list, i)] = true;
        for (const auto &l : data.lines)
            if (!construction.count(l.first))
                segments.push_back(line_segment(data.point(solved, l.second.a), data.point(solved, l.second.b)));
        for (const auto &c : data.circles) {
            if (construction.count(c.first)) continue;
            const CircleRef &ref = c.second;
            const P2 centre = data.point(solved, ref.centre);
            if (ref.radius >= 0) loops.push_back(circle_loop(centre, data.radius(solved, ref)));
            else segments.push_back(arc_segment(data.point(solved, ref.from), data.point(solved, ref.to), centre, ref.ccw));
        }
    }

private:
    void add(const Residuals &e, const std::string &origin) {
        std::vector<double> probe;
        e(data.guess, probe);
        equations_.push_back(e);
        origins_.insert(origins_.end(), probe.size(), origin);
    }

    std::string origin_of(size_t equation) const {
        return equation < origins_.size() ? origins_[equation] : where_;
    }

    bool points(const Value *object) {
        for (size_t i = 0; object && i < object->members.size(); ++i) {
            double p[2];
            const daijson::Member &m = object->members[i];
            if (!recipe_.point2(m.value, p, where_ + ".points." + m.key)) return false;
            data.points[m.key] = (int)data.guess.size();
            data.guess.insert(data.guess.end(), { p[0], p[1] });
        }
        return true;
    }

    bool known(const std::string &point, const std::string &at) {
        return data.points.count(point) ? true : recipe_.fail(at, "there is no point \"" + point + "\"");
    }

    bool lines(const Value *object) {
        for (size_t i = 0; object && i < object->members.size(); ++i) {
            const daijson::Member &m = object->members[i];
            const std::string at = where_ + ".lines." + m.key;
            if (m.value->size() != 2) return recipe_.fail(at, "[point, point] is expected");
            const LineRef l{ name_at(m.value, 0), name_at(m.value, 1) };
            if (!known(l.a, at) || !known(l.b, at)) return false;
            data.lines[m.key] = l;
        }
        return true;
    }

    bool arcs(const Value *object) {
        for (size_t i = 0; object && i < object->members.size(); ++i) {
            const daijson::Member &m = object->members[i];
            const std::string at = where_ + ".arcs." + m.key;
            CircleRef c;
            const Value *centre = m.value->get("center"), *from = m.value->get("from"), *to = m.value->get("to");
            if (!centre || !from || !to) return recipe_.fail(at, "\"center\", \"from\" and \"to\" are expected");
            c.centre = centre->string();
            c.from = from->string();
            c.to = to->string();
            const Value *ccw = m.value->get("ccw");
            c.ccw = !ccw || ccw->boolean;
            if (!known(c.centre, at) || !known(c.from, at) || !known(c.to, at)) return false;
            data.circles[m.key] = c;
        }
        return true;
    }

    bool circles(const Value *object) {
        for (size_t i = 0; object && i < object->members.size(); ++i) {
            const daijson::Member &m = object->members[i];
            const std::string at = where_ + ".circles." + m.key;
            CircleRef c;
            const Value *centre = m.value->get("center");
            c.centre = centre ? centre->string() : "";
            if (!known(c.centre, at)) return false;
            c.radius = (int)data.guess.size();
            data.guess.push_back(recipe_.required(m.value, "r", at));
            data.circles[m.key] = c;
        }
        return true;
    }

    /* ["kind", ref, ..., value?]; "fix" may name the position it pins to. */
    bool constraint(const Value *row, const std::string &at, Residuals &out) {
        Constraint c;
        c.kind = row->at(0) ? row->at(0)->string() : "";
        int refs = 0;
        bool has_value = false;
        if (!signature(c.kind, &refs, &has_value)) return recipe_.fail(at, "unknown constraint \"" + c.kind + "\"");
        for (int i = 1; i <= refs; ++i) {
            c.refs.push_back(name_at(row, (size_t)i));
            const std::string &r = c.refs.back();
            if (!data.points.count(r) && !data.lines.count(r) && !data.circles.count(r))
                return recipe_.fail(at, "there is nothing called \"" + r + "\"");
        }
        const Value *extra = row->at((size_t)refs + 1);
        if (has_value) {
            if (!extra) return recipe_.fail(at, "\"" + c.kind + "\" needs a number");
            c.value = recipe_.number(extra, at);
        }
        if (c.kind == "fix" && data.points.count(c.refs[0])) {
            const P2 drawn = data.point(data.guess, c.refs[0]);
            double p[2] = { drawn.x, drawn.y };
            if (extra && !recipe_.point2(extra, p, at)) return false;
            c.value = p[0];
            c.value2 = p[1];
        }
        std::string why;
        return equations(data, c, out, &why) || recipe_.fail(at, why);
    }

public:
    Constrained data;
    std::vector<double> solved;

private:
    Recipe &recipe_;
    std::string where_;
    std::vector<Residuals> equations_;
    std::vector<std::string> origins_;
};

}  // namespace

bool solve_sketch(Recipe &recipe, const Value *sketch, const std::string &where,
                  std::vector<Segment> &edges, std::vector<Loop> &loops, int *freedom) {
    Reader reader(recipe, where);
    if (!reader.entities(sketch) || !reader.constraints(sketch->get("constraints")) || !recipe.ok()) return false;
    if (!reader.solve_all(freedom)) return false;
    reader.edges(sketch, edges, loops);
    return true;
}

}  // namespace daicad
