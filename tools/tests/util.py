"""Shared by the tests: load a script from tools/ whose name has a hyphen."""
import importlib.util
import os
import subprocess
import tempfile
from unittest import mock

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(TOOLS, "tests", "data")


def load(script):
    name = script.replace("-", "_").removesuffix(".py")
    spec = importlib.util.spec_from_file_location(name, os.path.join(TOOLS, script))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def scratch_repo(test):
    """Make an empty git repository, change into it for the length of the
    test, and return its path.

    git, as the scripts under test run it, must see only that repository:
    no global ignore file hiding the test's files, and none of the GIT_*
    variables a hook exports, which would point it at another one.
    """
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
    env["GIT_CONFIG_GLOBAL"] = os.devnull
    env["GIT_CONFIG_NOSYSTEM"] = "1"
    patch = mock.patch.dict(os.environ, env, clear=True)
    patch.start()
    test.addCleanup(patch.stop)
    tmp = tempfile.TemporaryDirectory()
    test.addCleanup(tmp.cleanup)
    subprocess.run(["git", "init", "-q", tmp.name], check=True)
    test.addCleanup(os.chdir, os.getcwd())
    os.chdir(tmp.name)
    return tmp.name
