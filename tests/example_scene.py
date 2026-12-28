"""The builder of an example (examples/<name>/scene.py) as a module of its own name: every
example calls its file scene.py, and `import scene` would hand the second test the first."""
import importlib.util
import os

EXAMPLES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples")


def example_scene(name):
    spec = importlib.util.spec_from_file_location("example_" + name, os.path.join(EXAMPLES, name, "scene.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module
