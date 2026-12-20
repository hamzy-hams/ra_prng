"""Imperative build customization for ra-core:
  1. sync canonical C sources from ../src/ra_core/c into ra_core/_csrc/ when
     building from a repository checkout so sdist builds are self-contained;
  2. compile ra_core/_csrc/ra_core_engine.c into the platform shared library
     for ctypes access (ra_core/_engine.py);
  3. compile the Cython BitGenerator extension (ra_core/_bitgen.pyx);
  4. tag the resulting wheel as platform-specific.
"""
import os
import platform
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

import numpy
from setuptools import Extension, setup
from setuptools.command.build_py import build_py as _build_py
from setuptools.dist import Distribution

try:
    from Cython.Build import cythonize
except ImportError:
    cythonize = None

_ROOT = Path(__file__).resolve().parent
_REPO_C_DIR = _ROOT.parent / "src" / "ra_core" / "c"
_STAGED_C_DIR = _ROOT / "ra_core" / "_csrc"
_C_FILES = ("ra_core.h", "ra_core.c", "ra_core_engine.h", "ra_core_engine.c")


def _sync_c_sources() -> Path:
    if _REPO_C_DIR.is_dir():
        _STAGED_C_DIR.mkdir(parents=True, exist_ok=True)
        for name in _C_FILES:
            src = _REPO_C_DIR / name
            dst = _STAGED_C_DIR / name
            if not dst.exists() or dst.read_bytes() != src.read_bytes():
                shutil.copy2(src, dst)
        return _STAGED_C_DIR
    if (_STAGED_C_DIR / "ra_core_engine.c").exists():
        return _STAGED_C_DIR
    raise FileNotFoundError(
        f"ra_core C sources not found in {_REPO_C_DIR} or {_STAGED_C_DIR}"
    )


def _arch_cflags() -> list[str]:
    override = os.environ.get("RA_CORE_ARCH_FLAGS")
    if override is not None:
        return shlex.split(override)
    machine = platform.machine().lower()
    if machine in ("x86_64", "amd64"):
        return ["-mavx2"]
    return ["-Wno-psabi"]


def _shared_lib_spec() -> tuple[str, list[str]]:
    if sys.platform == "darwin":
        return "libra_core_engine.dylib", ["-fPIC", "-dynamiclib"]
    if sys.platform == "win32":
        return "ra_core_engine.dll", ["-shared"]
    return "libra_core_engine.so", ["-fPIC", "-shared"]


def _find_cc() -> list[str]:
    env_cc = os.environ.get("CC")
    if env_cc:
        return shlex.split(env_cc)
    for candidate in ("cc", "gcc", "clang"):
        found = shutil.which(candidate)
        if found:
            return [found]
    sys.exit(
        "ra-core: no C compiler found on PATH (checked CC, cc, gcc, clang). "
        "Install a C compiler and retry."
    )


def _relpath(p: Path) -> str:
    return os.path.relpath(p, _ROOT).replace(os.sep, "/")


_C_INCLUDE_DIR = _sync_c_sources()
_C_SOURCE = _C_INCLUDE_DIR / "ra_core_engine.c"
_CFLAGS = ["-O3", *_arch_cflags(), "-std=gnu17", "-include", "stdalign.h"]

_bitgen_pyx = _ROOT / "ra_core" / "_bitgen.pyx"
_bitgen_c_fallback = _ROOT / "ra_core" / "_bitgen.c"

if cythonize is not None:
    _ext_modules = cythonize(
        [
            Extension(
                "ra_core._bitgen",
                sources=[_relpath(_bitgen_pyx), _relpath(_C_SOURCE)],
                include_dirs=[numpy.get_include(), _relpath(_C_INCLUDE_DIR)],
                extra_compile_args=_CFLAGS,
            )
        ],
        language_level=3,
    )
elif _bitgen_c_fallback.exists():
    _ext_modules = [
        Extension(
            "ra_core._bitgen",
            sources=[_relpath(_bitgen_c_fallback), _relpath(_C_SOURCE)],
            include_dirs=[numpy.get_include(), _relpath(_C_INCLUDE_DIR)],
            extra_compile_args=_CFLAGS,
        )
    ]
else:
    raise RuntimeError(
        "Cython is required to compile ra_core/_bitgen.pyx when pre-generated _bitgen.c is absent."
    )

for _ext in _ext_modules:
    _ext.sources = [_relpath(Path(s)) for s in _ext.sources]


class BuildPyWithCEngine(_build_py):
    """Compile ra_core_engine.c into the platform shared library inside build_lib/ra_core/."""

    def run(self):
        super().run()
        self._build_shared_library()

    def _build_shared_library(self):
        cc = _find_cc()
        lib_name, link_flags = _shared_lib_spec()
        out_dir = Path(self.build_lib) / "ra_core"
        out_dir.mkdir(parents=True, exist_ok=True)
        out_path = out_dir / lib_name
        cmd = [*cc, *_CFLAGS, *link_flags, str(_C_SOURCE), "-o", str(out_path)]
        self.announce("building ra_core engine: " + " ".join(cmd), level=2)
        subprocess.run(cmd, check=True)


class BinaryDistribution(Distribution):
    """Mark wheel as platform-specific."""

    def has_ext_modules(self):
        return True


setup(
    cmdclass={"build_py": BuildPyWithCEngine},
    distclass=BinaryDistribution,
    ext_modules=_ext_modules,
)
