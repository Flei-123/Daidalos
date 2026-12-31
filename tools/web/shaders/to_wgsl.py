#!/usr/bin/env python3
"""SPIR-V of the engine's shaders to the WGSL the browser gets.

    tools/web/shaders/to_wgsl.py <shader.spv>... <out-dir>

Vulkan and WebGPU name resources differently. In the WGSL
    binding = 16 * the binding in GLSL + the place in an array of textures
    a sampler lies SAMPLER_BINDINGS above the texture it came with
src/webgpu/shader_bindings.hpp reads them back.
"""
import os
import re
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import directives
import push_constants
import sample_mask
import shared_samplers
import spec_expressions
from spirv_text import result
from texture_copies import own_copies
from toolchain import ShaderError, assemble, disassemble, optimize, run

ARRAY_ROOM = 16
SAMPLER_BINDINGS = 500
BINDING = re.compile(r"(OpDecorate (%\d+) Binding) (\d+)")


def make_room_for_arrays(lines):
    return [BINDING.sub(lambda m: "%s %d" % (m.group(1), int(m.group(3)) * ARRAY_ROOM), line) for line in lines]


def lift_samplers(lines):
    parsed = [result(line) for line in lines]
    kinds = {i for i, op, _ in parsed if op == "OpTypeSampler"}
    pointers = {i for i, op, words in parsed if op == "OpTypePointer" and words[1] in kinds}
    samplers = {i for i, op, words in parsed if op == "OpVariable" and words[0] in pointers}

    def lifted(match):
        return "%s %d" % (match.group(1), int(match.group(3)) + (SAMPLER_BINDINGS if match.group(2) in samplers else 0))
    return [BINDING.sub(lifted, line) for line in lines]


def types_first(lines):
    """The pass that splits combined samplers uses the types of samplers and textures above the line that makes them."""
    samplers, pointers, rest = [], {}, []
    for line in lines:
        _, op, words = result(line)
        if op == "OpTypeSampler":
            samplers.append(line)
        elif op == "OpTypePointer" and words[0] == "UniformConstant":
            pointers.setdefault(words[1], []).append(line)
        else:
            rest.append(line)
    first_type = next(i for i, line in enumerate(rest) if " = OpType" in line)
    out = []
    for line in rest[:first_type] + samplers + rest[first_type:]:
        made, op, _ = result(line)
        out += [line] + (pointers.get(made, []) if op.startswith("OpType") else [])
    return out


def to_wgsl(binary):
    lines = optimize(make_room_for_arrays(disassemble(binary)), "--descriptor-array-scalar-replacement")
    lines = optimize(own_copies(lines), "--split-combined-image-sampler", "--eliminate-dead-code-aggressive",
                     "--eliminate-dead-variables")
    lines, forms = spec_expressions.take_out(sample_mask.as_number(types_first(lift_samplers(lines))))
    with tempfile.TemporaryDirectory() as folder:
        spv, wgsl = os.path.join(folder, "shader.spv"), os.path.join(folder, "shader.wgsl")
        with open(spv, "wb") as f:
            f.write(assemble(lines))
        run("naga", "--compact", "--capabilities", "all", spv, wgsl)
        with open(wgsl) as f:
            text = spec_expressions.put_back(f.read(), forms)
    return directives.complete(shared_samplers.share(push_constants.as_uniform(text)))


def convert(source, folder):
    name = os.path.basename(source)[:-len(".spv")]
    with open(source, "rb") as f:
        text = to_wgsl(f.read())
    with open(os.path.join(folder, name + ".wgsl"), "w") as f:
        f.write(text)


def main(arguments):
    *sources, folder = arguments
    os.makedirs(folder, exist_ok=True)
    failed = 0
    with ThreadPoolExecutor() as pool:
        for source, job in [(s, pool.submit(convert, s, folder)) for s in sources]:
            try:
                job.result()
            except ShaderError as error:
                failed += 1
                print("   !! %s: %s" % (source, error), file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
