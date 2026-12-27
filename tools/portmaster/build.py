#!/usr/bin/env python3
"""Cross-build jill-recomp and jill-data for PortMaster AArch64 Linux.

The generic download/stub/toolchain structure is adapted from the GPL-3.0-or-later
3D Ultra Minigolf recomp PortMaster tooling. Jill target names, options, metadata,
and build-information policy are specific to this project.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

from portmaster_common import (  # noqa: E402
    BINARY_NAMES,
    GAME_BINARY,
    LICENSE_FILES,
    ROOT,
    RUNTIME_LINKAGE,
    SDL_SHA256,
    SDL_URL,
    SDL_VERSION,
    TARGET,
    ZIG_VERSION,
)


def run(command: list[object], **kwargs: object) -> None:
    printable = [str(item) for item in command]
    print("+", subprocess.list2cmdline(printable), flush=True)
    subprocess.run(printable, check=True, **kwargs)


def find_zig(explicit: str | None) -> Path:
    if explicit:
        return Path(explicit).resolve()
    if os.environ.get("ZIG_EXE"):
        return Path(os.environ["ZIG_EXE"]).resolve()
    found = shutil.which("zig")
    if found:
        return Path(found).resolve()
    try:
        import ziglang
    except ImportError as error:
        raise RuntimeError(
            "Pinned Zig not found; install tools/requirements-portmaster.txt or pass --zig"
        ) from error
    return Path(ziglang.__file__).parent / ("zig.exe" if os.name == "nt" else "zig")


def find_ninja() -> str | None:
    found = shutil.which("ninja")
    if found:
        return found
    try:
        import ninja
    except ImportError:
        return None
    return str(Path(ninja.BIN_DIR) / ("ninja.exe" if os.name == "nt" else "ninja"))


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while chunk := stream.read(1024 * 1024):
            digest.update(chunk)
    return digest.hexdigest()


def pinned_zig_version(zig: Path) -> str:
    """Refuse an arbitrary system Zig; the release toolchain is version-pinned."""
    version = subprocess.check_output([str(zig), "version"], text=True).strip()
    if version != ZIG_VERSION:
        raise RuntimeError(f"Zig {ZIG_VERSION} is required, found {version!r} at {zig}")
    return version


def _remove_cached_directory(path: Path) -> None:
    if path.is_symlink():
        raise RuntimeError(f"Refusing to replace a symlinked build cache: {path}")
    if path.exists():
        if not path.is_dir():
            raise RuntimeError(f"Build cache is not a directory: {path}")
        shutil.rmtree(path)


def sdl_headers(work: Path) -> Path:
    """Return verified SDL 2.0.12 headers, downloading the pinned archive once."""
    destination = work / "sdl2-headers"
    stamp = work / "sdl2-headers.sha256"
    if (destination / "SDL.h").is_file() and stamp.is_file():
        if stamp.read_text(encoding="ascii").strip() == SDL_SHA256:
            return destination
        raise RuntimeError("Cached SDL headers have the wrong provenance; remove the build directory")

    archive = work / f"SDL2-{SDL_VERSION}.tar.gz"
    if not archive.is_file() or sha256(archive) != SDL_SHA256:
        partial = archive.with_name(archive.name + ".part")
        partial.unlink(missing_ok=True)
        print(f"Downloading {SDL_URL}")
        try:
            with urllib.request.urlopen(SDL_URL, timeout=90) as response, partial.open("wb") as output:
                shutil.copyfileobj(response, output)
            if sha256(partial) != SDL_SHA256:
                raise RuntimeError("SDL2 archive SHA-256 mismatch")
            os.replace(partial, archive)
        finally:
            partial.unlink(missing_ok=True)

    _remove_cached_directory(destination)
    destination.mkdir(parents=True, exist_ok=False)
    prefix = f"SDL2-{SDL_VERSION}/include/"
    seen: set[PurePosixPath] = set()
    with tarfile.open(archive, "r:gz") as bundle:
        for member in bundle.getmembers():
            if not member.isfile() or not member.name.startswith(prefix):
                continue
            relative_name = member.name[len(prefix) :]
            relative = PurePosixPath(relative_name)
            if (
                not relative_name
                or "\\" in relative_name
                or relative.is_absolute()
                or ".." in relative.parts
                or "." in relative.parts
                or not relative.parts
                or ":" in relative.parts[0]
                or relative in seen
            ):
                raise RuntimeError(f"Unsafe or duplicate path in SDL2 archive: {member.name}")
            seen.add(relative)
            target = destination.joinpath(*relative.parts)
            target.parent.mkdir(parents=True, exist_ok=True)
            source = bundle.extractfile(member)
            if source is None:
                raise RuntimeError(f"Cannot read SDL2 header: {member.name}")
            with source, target.open("wb") as output:
                shutil.copyfileobj(source, output)
    if not (destination / "SDL.h").is_file():
        raise RuntimeError("SDL.h was not found in the downloaded archive")
    stamp.write_text(SDL_SHA256 + "\n", encoding="ascii", newline="\n")
    return destination


def make_stub(zig: Path, headers: Path, work: Path, target: str, env: dict[str, str]) -> Path:
    """Build the link-only SDL stub; package.py's allowlist can never ship it."""
    names: set[str] = set()
    patterns = (
        re.compile(r"extern\s+DECLSPEC\s+[^;]*?\bSDLCALL\s+(SDL_\w+)\s*\(", re.DOTALL),
        re.compile(r"\bDECLSPEC\s+[^;]*?\bSDLCALL\s+(SDL_\w+)\s*\(", re.DOTALL),
    )
    for header in headers.glob("SDL*.h"):
        text = header.read_text(encoding="utf-8", errors="ignore")
        for pattern in patterns:
            names.update(pattern.findall(text))
    if not names:
        raise RuntimeError("No SDL functions found in headers")
    source = work / "sdl2_stub.c"
    source.write_text(
        "/* Link-only SDL2 stub; never shipped or loaded on the device. */\n"
        + "".join(f"void {name}(void) {{}}\n" for name in sorted(names)),
        encoding="utf-8",
        newline="\n",
    )
    library = work / "libSDL2-2.0.so.0"
    run(
        [
            zig,
            "cc",
            "-target",
            target,
            "-shared",
            "-Wl,-soname,libSDL2-2.0.so.0",
            "-o",
            library,
            source,
        ],
        env=env,
    )
    print(f"Generated link-only stub with {len(names)} SDL symbols")
    return library


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--zig", help="Path to the pinned Zig 0.16.0 executable")
    parser.add_argument("--out", type=Path, default=ROOT / "build-portmaster")
    parser.add_argument("--target", choices=(TARGET,), default=TARGET)
    parser.add_argument("--build-type", default="Release")
    parser.add_argument("--version", default="", help="Version reported by the executables")
    parser.add_argument("--keep-symbols", action="store_true", help="Do not strip; package.py will reject these binaries")
    args = parser.parse_args(argv)
    try:
        zig = find_zig(args.zig)
        zig_version = pinned_zig_version(zig)
        ninja = find_ninja()
        out = args.out.resolve()
        work = out / "_work"
        work.mkdir(parents=True, exist_ok=True)
        local_cache = work / "zig-local-cache"
        global_cache = ROOT / ".tools" / "zig-global-cache"
        local_cache.mkdir(exist_ok=True)
        global_cache.mkdir(parents=True, exist_ok=True)
        env = dict(
            os.environ,
            ZIG_EXE=str(zig),
            ZIG_TARGET=args.target,
            ZIG_LOCAL_CACHE_DIR=str(local_cache),
            ZIG_GLOBAL_CACHE_DIR=str(global_cache),
        )
        headers = sdl_headers(work)
        stub = make_stub(zig, headers, work, args.target, env)
        strip_flag = "" if args.keep_symbols else " -Wl,--strip-all"
        configure = [
            "cmake",
            "-S",
            ROOT,
            "-B",
            out,
            "-G",
            "Ninja",
            f"-DCMAKE_BUILD_TYPE={args.build_type}",
            f"-DCMAKE_TOOLCHAIN_FILE={HERE / 'zig-aarch64.cmake'}",
            f"-DZIG_TARGET={args.target}",
            "-DCMAKE_CXX_FLAGS=-stdlib=libc++",
            f"-DCMAKE_EXE_LINKER_FLAGS=-stdlib=libc++{strip_flag}",
            f"-DJILL_VERSION={args.version}",
            f"-DJILL_SDL2_STUB_LIB={stub}",
            f"-DJILL_SDL2_HEADERS={headers}",
            "-DJILL_BUILD_TESTS=OFF",
            "-DJILL_BUILD_SDL=ON",
        ]
        if ninja:
            configure.append(f"-DCMAKE_MAKE_PROGRAM={ninja}")
        run(configure, env=env)
        run(["cmake", "--build", out, "--target", GAME_BINARY, "jill-data"], env=env)
        build_info = {
            "schema_version": 1,
            "target": args.target,
            "build_type": args.build_type,
            "zig_version": zig_version,
            "sdl_headers_version": SDL_VERSION,
            "sdl_headers_sha256": SDL_SHA256,
            "stripped": not args.keep_symbols,
            "runtime_linkage": RUNTIME_LINKAGE,
            "cache_scope": "global cache limited to this project; local cache unique to this build",
            "binaries": {
                name: {"sha256": sha256(out / name)}
                for name in BINARY_NAMES
            },
            "license_files": list(LICENSE_FILES),
        }
        (out / "build-info.json").write_text(
            json.dumps(build_info, indent=2, sort_keys=True) + "\n",
            encoding="utf-8",
            newline="\n",
        )
    except (OSError, RuntimeError, ValueError, tarfile.TarError, subprocess.CalledProcessError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    print(f"Built {out / GAME_BINARY}")
    print(f"Built {out / 'jill-data'}")
    print(f"Build info: {out / 'build-info.json'}")
    print("Next: inspect both ELF files with tools/portmaster/inspect_elf.py")
    return 0


# Imported late so the constant remains available to callers without duplication.
from portmaster_common import DATA_BINARY  # noqa: E402


if __name__ == "__main__":
    raise SystemExit(main())
