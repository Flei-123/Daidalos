"""gl_SampleMask as the one number WGSL has. SPIR-V has an array of one, which naga cannot write."""
from spirv_text import Module, result


def _one(parsed, op, *words):
    return next((i for i, o, w in parsed if o == op and w[:len(words)] == list(words)), None)


def as_number(lines):
    parsed = [result(line) for line in lines]
    mask = next((w[0] for _, op, w in parsed if op == "OpDecorate" and w[1:] == ["BuiltIn", "SampleMask"]), None)
    if mask is None:
        return lines
    module = Module(lines)
    number = _one(parsed, "OpTypeInt", "32", "0")
    pointer = module.fresh()
    module.head = [line if result(line)[0] != mask else "%s = OpVariable %s Output" % (mask, pointer)
                   for line in module.head]
    module.head.insert(module.head.index("%s = OpTypeInt 32 0" % number) + 1,
                       "%s = OpTypePointer Output %s" % (pointer, number))
    module.functions = [_store_number(module, function, mask, number) for function in module.functions]
    return module.lines()


def _store_number(module, function, mask, number):
    out, places = [], set()
    for line in function:
        made, op, words = result(line)
        if op == "OpAccessChain" and words[1] == mask:
            places.add(made)
        elif op == "OpStore" and words[0] in places:
            value = module.fresh()
            out += ["%s = OpBitcast %s %s" % (value, number, words[1]), "OpStore %s %s" % (mask, value)]
        else:
            out.append(line)
    return out
