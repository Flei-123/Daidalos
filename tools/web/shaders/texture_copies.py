"""One copy of a function per texture it is called with.

WGSL functions may take textures, but naga loses track of which sampler compares when one is
handed on, so no function takes one any more.
"""
from spirv_text import Module, ID, result, with_ids


class _Copies:
    def __init__(self, module):
        self.module = module
        parsed = [result(line) for line in module.head]
        self.textures = {i for i, op, words in parsed if op == "OpTypePointer" and words[0] == "UniformConstant"}
        self.types = {i: words for i, op, words in parsed if op == "OpTypeFunction"}
        self.taking = {result(f[0])[0]: f for f in module.functions if self.texture_places(f)}
        self.made = {}
        self.queue = []

    @staticmethod
    def parameters(function):
        return [(i, words[0]) for i, op, words in map(result, function) if op == "OpFunctionParameter"]

    def texture_places(self, function):
        return [k for k, (_, kind) in enumerate(self.parameters(function)) if kind in self.textures]

    def type_without(self, words):
        wanted = [words[0]] + [w for w in words[1:] if w not in self.textures]
        for known, have in self.types.items():
            if have == wanted:
                return known
        new = self.module.fresh()
        self.types[new] = wanted
        self.module.head.append("%s = OpTypeFunction %s" % (new, " ".join(wanted)))
        return new

    def copy_of(self, name, textures):
        key = (name,) + textures
        if key not in self.made:
            function = self.taking[name]
            places = self.texture_places(function)
            parameters = self.parameters(function)
            names = {parameters[place][0]: texture for place, texture in zip(places, textures)}
            gone = set(names)
            body = [line for line in function if result(line)[0] not in gone]
            made, op, words = result(body[0])
            body[0] = "%s = %s %s" % (made, op, " ".join(words[:-1] + [self.type_without(self.types[words[-1]])]))
            for line in body:
                if result(line)[0]:
                    names[result(line)[0]] = self.module.fresh()
            self.made[key] = names[name]
            self.queue.append([body[0].replace(name + " =", names[name] + " =")] + [with_ids(l, names) for l in body[1:]])
        return self.made[key]

    def point_at_copies(self, function):
        for k, line in enumerate(function):
            made, op, words = result(line)
            if op != "OpFunctionCall" or words[1] not in self.taking:
                continue
            places = self.texture_places(self.taking[words[1]])
            given = words[2:]
            copy = self.copy_of(words[1], tuple(given[p] for p in places))
            rest = [w for p, w in enumerate(given) if p not in places]
            function[k] = "%s = OpFunctionCall %s" % (made, " ".join([words[0], copy] + rest))
        return function


def own_copies(lines):
    module = Module(lines)
    copies = _Copies(module)
    copies.queue = [f for f in module.functions if result(f[0])[0] not in copies.taking]
    module.functions = []
    while copies.queue:
        module.functions.append(copies.point_at_copies(copies.queue.pop(0)))
    module.drop_orphans()
    return module.lines()
