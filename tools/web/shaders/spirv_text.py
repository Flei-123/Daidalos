"""SPIR-V as the lines spirv-dis writes: what the passes here need to know about them."""
import re

ID = re.compile(r"%\d+")
RESULT = re.compile(r"(%\d+) = (Op\w+) ?(.*)")


def result(line):
    """(id, opcode, operands) of a line that makes something, else (None, opcode, operands)."""
    made = RESULT.match(line)
    if made:
        return made.group(1), made.group(2), made.group(3).split()
    words = line.split()
    return None, words[0] if words else "", words[1:]


def with_ids(line, names):
    return ID.sub(lambda m: names.get(m.group(0), m.group(0)), line)


class Module:
    """Head (types, constants, globals) and functions of a module."""

    def __init__(self, lines):
        start = next(i for i, line in enumerate(lines) if " = OpFunction " in line)
        self.head, self.functions = lines[:start], []
        for line in lines[start:]:
            if " = OpFunction " in line:
                self.functions.append([])
            self.functions[-1].append(line)
        self.last = max(int(i[1:]) for line in lines for i in ID.findall(line))

    def fresh(self):
        self.last += 1
        return "%%%d" % self.last

    def lines(self):
        return self.head + [line for function in self.functions for line in function]

    def drop_orphans(self):
        """Names and decorations of things that are gone."""
        made = {result(line)[0] for line in self.lines()}
        self.head = [line for line in self.head
                     if not line.startswith(("OpName ", "OpMemberName ", "OpDecorate ", "OpMemberDecorate "))
                     or line.split()[1] in made]
