#!/usr/bin/env python3
"""Configure and build LF2.

The toolchain is whatever CC/CXX say; when they are unset Clang is used if it
is on PATH, else the platform's `cc` and `c++`. A build directory is refused only
when it was configured with a DIFFERENT compiler than this invocation would
use -- reusing one cache across toolchains corrupts the build, which is a
hygiene rule about the cache, not a ban on any compiler. RelWithDebInfo keeps
symbols for JIT crash reports and reverse-engineering
probes while optimizing the native host.
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

from product_version import add_product_options, product_definitions
from source_dependencies import DependencyError, resolve_runtime_dependencies
from target_libraries import provision


ROOT = Path(__file__).resolve().parents[2]


def pick_compilers(cache: Path) -> tuple[str, str]:
    # An existing cache already owns concrete compiler paths. With no explicit
    # override, keep using them; asking CMake to replace them in-place mixes two
    # toolchains' dependency state. A fresh tree remains platform-neutral.
    cc = os.environ.get("CC") or cached_compiler(cache, "C") or default_compiler("clang", "cc")
    cxx = os.environ.get("CXX") or cached_compiler(cache, "CXX") or default_compiler("clang++", "c++")
    return cc, cxx


def default_compiler(preferred: str, fallback: str) -> str:
    return preferred if shutil.which(preferred) else fallback


def cached_compiler(cache: Path, language: str) -> str | None:
    key = f"CMAKE_{language}_COMPILER:"
    if not cache.is_file():
        return None
    for line in cache.read_text(errors="replace").splitlines():
        if line.startswith(key):
            _, separator, value = line.partition("=")
            if separator:
                return value
    return None


def same_program(a: str, b: str) -> bool:
    """The same executable, compared by what it resolves to -- so
    /usr/bin/clang and an absolute path to it are one compiler, while two
    different installs of clang are not."""
    try:
        return Path(shutil.which(a) or a).resolve() == Path(shutil.which(b) or b).resolve()
    except OSError:
        return False


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build" / "clang")
    parser.add_argument("--configure-only", action="store_true")
    parser.add_argument(
        "--refresh-dependencies",
        action="store_true",
        help="replace only build/deps runtime checkouts with clean pinned clones",
    )
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    parser.add_argument("--appimage", action="store_true",
                        help="for the package built in the Ubuntu 22.04 image: OpenSSL is held in the program, as the "
                             "system's own is loaded beside it, and fmt stands in for the missing std::format")
    add_product_options(parser)
    args = parser.parse_args()
    build = args.build_dir.resolve()

    cache = build / "CMakeCache.txt"
    missing = [tool for tool in ("cmake",) if shutil.which(tool) is None]
    cc, cxx = pick_compilers(cache)
    missing += [name for name in (cc, cxx)
                if shutil.which(name) is None and "/" not in name]
    if missing:
        raise SystemExit(
            f"missing required build tool(s): {', '.join(missing)}. Install a C "
            "toolchain and cmake (macOS: brew install cmake; Fedora: sudo dnf "
            "install gcc gcc-c++ cmake; Debian: sudo apt install build-essential cmake), "
            "or point CC/CXX at the ones you have."
        )

    mismatched = []
    for language, wanted in (("C", cc), ("CXX", cxx)):
        cached = cached_compiler(cache, language)
        if cached and not same_program(cached, wanted):
            mismatched.append(f"{language}={cached} (wanted {wanted})")
    if mismatched:
        raise SystemExit(
            f"{build} was configured with {'; '.join(mismatched)}. Reusing one "
            "build directory across compilers corrupts it: choose a clean "
            "build directory (--build-dir) or keep CC/CXX stable."
        )

    try:
        dependencies = resolve_runtime_dependencies(
            ROOT, refresh=args.refresh_dependencies
        )
    except DependencyError as error:
        raise SystemExit(f"runtime dependencies: {error}") from error
    print(
        "runtime dependencies: 2 exact clean pins; "
        f"x86port={dependencies['x86port']} jit-common={dependencies['jit-common']}"
    )

    jobs = args.jobs
    if sys.platform == "darwin":
        definitions, prefix = provision("macos", jobs)
        definitions.append(f"-DOPENSSL_ROOT_DIR={prefix}")
    else:
        # Every other library is the system's, or the AppImage stack's.
        definitions, prefix = [], provision("linux", jobs)[1]
    subprocess.run(
        [
            "cmake",
            "-S",
            str(ROOT),
            "-B",
            str(build),
            f"-DCMAKE_C_COMPILER={cc}",
            f"-DCMAKE_CXX_COMPILER={cxx}",
            "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
            "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON",
            f"-DPython3_EXECUTABLE={sys.executable}",
            f"-DX86PORT_DIR={dependencies['x86port']}",
            f"-DX86PORT_JITCOMMON_DIR={dependencies['jit-common']}",
            f"-DLF2_FFMPEG_ROOT={prefix}",
            *definitions,
            f"-DOPENSSL_USE_STATIC_LIBS={'ON' if args.appimage else 'OFF'}",
            f"-DLUCENT_FORMAT_BACKEND={'fmt' if args.appimage else 'auto'}",
            *product_definitions(args),
        ],
        cwd=ROOT,
        check=True,
    )
    if not args.configure_only:
        subprocess.run(["cmake", "--build", str(build),
                        "--parallel", str(jobs)],
                       cwd=ROOT,
                       check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
