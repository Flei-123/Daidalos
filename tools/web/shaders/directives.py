"""WGSL wants its directives above everything else."""
import re

DIRECTIVE = re.compile(r"^(?:enable|requires|diagnostic)\b[^\n]*;\n", re.MULTILINE)

# GLSL allows sampling inside a branch that differs from pixel to pixel; WGSL only when asked to.
NON_UNIFORM_SAMPLING = "diagnostic(off, derivative_uniformity);\n"


def complete(wgsl):
    found = DIRECTIVE.findall(wgsl)
    return "".join([NON_UNIFORM_SAMPLING, *found]) + DIRECTIVE.sub("", wgsl)
