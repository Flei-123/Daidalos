"""Push constants as a uniform block with a dynamic offset.

Browsers offer at most 64 bytes of immediate data, a material needs 128. The last group is
shared with real descriptor sets, so the block sits at a binding none of them uses.
"""
import re

PUSH_GROUP = 3
PUSH_BINDING = 900
IMMEDIATE = re.compile(r"var<immediate> (\w+): (\w+);")


def as_uniform(wgsl):
    return IMMEDIATE.sub(lambda m: "@group(%d) @binding(%d)\nvar<uniform> %s: %s;" %
                         (PUSH_GROUP, PUSH_BINDING, m.group(1), m.group(2)), wgsl)
