"""Imperative build customization for ra-prng (legacy ra_prng2 binding):
compiles src/ra_prng2/c/ra_prng2_struct.c into bindings/cpython/libra_prng2.*
and marks the wheel as platform-specific. All package metadata lives in pyproject.toml.
"""
import os
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

from setuptools import setup
from setuptools.command.build_py import build_py as _build_py
from setuptools.dist import Distribution

_ROOT = Path(__file__).resolve().parent
_C_SOURCE = _ROOT / "src" / "ra_prng2" / "c" / "ra_prng2_struct.c"


def _arch_cflags() -> list[str]:
    override = os.environ.get("RA_CORE_ARCH_FLAGS")
    if override is not None:
        return shlex.split(override)
    return []


def _shared_lib_spec() -> tuple[str, list[str]]:
    if sys.platform == "darwin":
        return "libra_prng2.dylib", ["-fPIC", "-dynamiclib"]
    if sys.platform == "win32":
        return "ra_prng2.dll", ["-shared"]
    return "libra_prng2.so", ["-fPIC", "-shared"]


def _find_cc() -> list[str]:
    env_cc = os.environ.get("CC")
    if env_cc:
        return shlex.split(env_cc)
    for candidate in ("cc", "gcc", "clang"):
        found = shutil.which(candidate)
        if found:
            return [found]
    sys.exit(
        "ra-prng: no C compiler found on PATH (checked CC, cc, gcc, clang). "
        "Install a C compiler and retry."
    )


_CFLAGS = ["-O3", *_arch_cflags(), "-std=gnu17", "-include", "stdalign.h"]


class BuildPyWithCEngine(_build_py):
    """Compile ra_prng2_struct.c into build_lib/bindings/cpython/."""

    def run(self):
        super().run()
        self._build_shared_library()

    def _build_shared_library(self):
        cc = _find_cc()
        lib_name, link_flags = _shared_lib_spec()
        out_dir = Path(self.build_lib) / "bindings" / "cpython"
        out_dir.mkdir(parents=True, exist_ok=True)
        out_path = out_dir / lib_name
        cmd = [*cc, *_CFLAGS, *link_flags, str(_C_SOURCE), "-o", str(out_path)]
        self.announce("building ra_prng2 C engine: " + " ".join(cmd), level=2)
        subprocess.run(cmd, check=True)


class BinaryDistribution(Distribution):
    """Mark wheel as platform-specific."""

    def has_ext_modules(self):
        return True


setup(cmdclass={"build_py": BuildPyWithCEngine}, distclass=BinaryDistribution)
