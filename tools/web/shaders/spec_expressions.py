"""Expressions of specialization constants (`!GLASS`, `CHARRED || WORN`).

naga reads the constants but not what is computed from them. So each expression passes through
as a constant of its own with a made up id, and becomes an `override` expression in the WGSL.
"""
import re

from spirv_text import result
from toolchain import ShaderError

FIRST_ID = 1000                 # of the made up ones; the engine's are far below
FORMS = { "LogicalNot": "!{0}", "LogicalOr": "({0} || {1})", "LogicalAnd": "({0} && {1})",
          "Select": "select({2}, {1}, {0})" }
OVERRIDE = re.compile(r"@id\((\d+)\) override (\w+): (\w+)[^;]*;")


def _plain(op, words, kinds):
    if op in ("OpConstantTrue", "OpConstantFalse"):
        return op[len("OpConstant"):].lower()
    if op != "OpConstant":
        return None
    # WGSL does not turn an integer literal into a float by itself inside select()
    if kinds.get(words[0]) == "Float" and words[1].lstrip("-").isdigit():
        return words[1] + ".0"
    return words[1]


def take_out(lines):
    """The lines without expressions, and {made up id: (expression, type)} with `#id#` for a constant."""
    known, kinds, out, forms, decorations = {}, {}, [], {}, []
    for line in lines:
        made, op, words = result(line)
        if op == "OpDecorate" and words[1] == "SpecId":
            known[words[0]] = "#%s#" % words[2]
        if op.startswith("OpType"):
            kinds[made] = op[len("OpType"):]
        if made and _plain(op, words, kinds) is not None:
            known[made] = _plain(op, words, kinds)
        if op == "OpSpecConstantOp":
            if words[1] not in FORMS:
                raise ShaderError("specialization constants with %s are not known to %s" % (words[1], __file__))
            number = FIRST_ID + len(forms)
            forms[number] = FORMS[words[1]].format(*(known[w] for w in words[2:]))
            known[made] = "#%d#" % number
            decorations.append("OpDecorate %s SpecId %d" % (made, number))
            line = "%s = OpSpecConstantFalse %s" % (made, words[0]) if kinds[words[0]] == "Bool" else \
                   "%s = OpSpecConstant %s 0" % (made, words[0])
        out.append(line)
    first_type = next(i for i, line in enumerate(out) if " = OpType" in line)
    return out[:first_type] + decorations + out[first_type:], forms


def put_back(wgsl, forms):
    names = {int(number): name for number, name, _ in OVERRIDE.findall(wgsl)}
    missing = {}

    def written(expression):
        return re.sub(r"#(\d+)#", lambda m: reference(int(m.group(1))), expression)

    def reference(number):
        if number in names:
            return names[number]
        if number in forms:
            return "(%s)" % written(forms[number])
        return missing.setdefault(number, "constant_%d" % number)

    def expression(match):
        number, name, kind = int(match.group(1)), match.group(2), match.group(3)
        if number not in forms:
            return match.group(0)
        return "override %s: %s = %s;" % (name, kind, written(forms[number]))

    wgsl = OVERRIDE.sub(expression, wgsl)
    return "".join("@id(%d) override %s: bool = false;\n" % pair for pair in sorted(missing.items())) + wgsl
