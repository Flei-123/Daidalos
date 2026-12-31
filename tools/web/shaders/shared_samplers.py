"""WebGPU allows 16 samplers per stage, our largest shader declares 29.

A sampler is merged only where the renderer provably writes the same VkSampler; the web layer
refuses a descriptor write that breaks this (src/webgpu/shader_bindings.hpp).
"""
import re

# The first name lends its sampler to the others.
SAME_SAMPLER = (
    ("uShadow", "uLampShadow", "uRainCover"),                       # renderer's shadow_sampler
    ("uBaseColor", "uORM", "uNormal", "uEmissive", "uDetail"),      # material set: tex_sampler
)

DECLARATION = re.compile(r"@group\(\d+\) @binding\(\d+\)\s+var (\w+): sampler(?:_comparison)?;\n")
PLACED = re.compile(r"@group\((\d+)\) @binding\((\d+)\)\s+var (\w+): sampler(?:_comparison)?;")
ARRAY_ELEMENT =re.compile(r"(\w+?)_u005b_(\d+)_u005d_sampler$")


def replacements(declared):
    """{sampler name: the sampler that stands in for it}"""
    found = {}
    first_of_array = {}
    for name in declared:
        element = ARRAY_ELEMENT.match(name)
        if element:
            first = first_of_array.setdefault(element.group(1), name)
            if first != name:
                found[name] = first
    for group in SAME_SAMPLER:
        present = [n + "_sampler" for n in group if n + "_sampler" in declared]
        found.update({other: present[0] for other in present[1:]})
    return found


def share(wgsl):
    swapped = replacements(DECLARATION.findall(wgsl))
    if not swapped:
        return wgsl
    where = {name: (int(group), int(binding)) for group, binding, name in PLACED.findall(wgsl)}
    # read by the web layer, which checks that the renderer writes the same sampler into both
    notes = "".join("// shared_sampler %d %d %d\n" % (where[other][0], where[other][1], where[first][1])
                    for other, first in sorted(swapped.items()))
    wgsl = DECLARATION.sub(lambda m: "" if m.group(1) in swapped else m.group(0), wgsl)
    return notes + re.sub(r"\b(%s)\b" % "|".join(swapped), lambda m: swapped[m.group(1)], wgsl)
