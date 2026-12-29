"""One scene of the film while it is being built: ProjectBuilder plus what both sets need."""
import os

from project_builder import ProjectBuilder

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.join(HERE, "project")


class Stage(ProjectBuilder):
    def model(self, name, model, at, turn=0, **more):
        """A model of ours; `file.glb#material` is what wears one of its materials."""
        file, _, only = model.partition("#")
        self.show(name, "models/%s.glb%s" % (file, "#" + only if only else ""), at, turn, **more)

    def found(self, name, thing, at, turn=0, **more):
        """A model of the library."""
        self.show(name, "library/polyhaven/%s/%s.glb" % (thing, thing), at, turn, **more)

    def show(self, name, asset, at, turn, props=None, **more):
        self.add(name, kind="empty", position=at, rotation=[0, turn, 0], props={"node.asset": asset, "renderer.enabled": 1, **(props or {})}, **more)

    def set(self, node, props):
        self.order("scene.set", project=self.project, scene=self.scene, node=node, props=props)

    def behave(self, node, script):
        with open(os.path.join(HERE, "scripts", script)) as source:
            self.order("script.write", project=self.project, scene=self.scene, path=script, source=source.read(), attach=node)
