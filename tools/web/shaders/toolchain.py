"""The programs that read and write SPIR-V. tools/web/get_shader_tools.sh fetches them."""
import os
import subprocess

HOME = os.environ.get("DAI_SHADER_TOOLS", os.path.expanduser("~/.cache/dai-shader-tools"))


class ShaderError(Exception):
    """A shader that cannot be turned into WGSL."""


def run(program, *args, given=None):
    done = subprocess.run([os.path.join(HOME, "bin", program), *args], input=given, capture_output=True)
    if done.returncode:
        raise ShaderError("%s: %s" % (program, done.stderr.decode(errors="replace").strip()[-1500:]))
    return done.stdout


def disassemble(binary):
    return run("spirv-dis", "--no-color", "--no-indent", "--no-header", "--raw-id", given=binary).decode().splitlines()


def assemble(lines):
    return run("spirv-as", "--preserve-numeric-ids", "--target-env", "vulkan1.0", "-o", "-", "-",
               given="\n".join(lines).encode())


def optimize(lines, *passes):
    return disassemble(run("spirv-opt", *passes, "-o", "-", "-", given=assemble(lines)))
