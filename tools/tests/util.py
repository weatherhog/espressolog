"""Shared by the tests: load a script from tools/ whose name has a hyphen."""
import importlib.util
import os

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(TOOLS, "tests", "data")


def load(script):
    name = script.replace("-", "_").removesuffix(".py")
    spec = importlib.util.spec_from_file_location(name, os.path.join(TOOLS, script))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module
