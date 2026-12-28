#!/usr/bin/env python3
"""Package the cross-built Jill binaries as a PortMaster ZIP, without any game data.

The build-information check, the ZIP layout with fixed timestamps and the final
integrity check are adapted from the GPL-3.0-or-later 3D Ultra Minigolf recomp
PortMaster tooling. The exact allowlist is specific to this project.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import xml.etree.ElementTree as ElementTree
import zipfile

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

from inspect_elf import inspect_elf, validate  # noqa: E402
from portmaster_common import (  # noqa: E402
    ARCHIVE_NAME,
    ARTWORK_SIZES,
    BINARY_NAMES,
    EXECUTABLE_FILES,
    FIXED_ZIP_TIMESTAMP,
    GAME_BINARY,
    LAUNCHER,
    LICENSE_FILES,
    MAX_GLIBC,
    PACKAGE_DIRECTORY_ALLOWLIST,
    PACKAGE_FILE_ALLOWLIST,
    PACKAGED_BINARY_NAMES,
    PORT_DIR,
    PORT_DIRECTORY,
    PORT_SUPPORT_FILES,
    ROOT,
    RUNTIME_LINKAGE,
    SDL_SHA256,
    TARGET,
    ZIG_VERSION,
)


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def check_build_info(info: object, binaries: dict[str, bytes]) -> None:
    """Refuse binaries that build.py did not produce with the pinned toolchain."""
    if not isinstance(info, dict):
        raise RuntimeError("build-info.json must contain a JSON object")
    expected = {
        "schema_version": 1,
        "target": TARGET,
        "build_type": "Release",
        "zig_version": ZIG_VERSION,
        "sdl_headers_sha256": SDL_SHA256,
        "stripped": True,
        "runtime_linkage": RUNTIME_LINKAGE,
        "license_files": list(LICENSE_FILES),
    }
    for key, value in expected.items():
        if info.get(key) != value:
            raise RuntimeError(f"build-info.json: {key} is {info.get(key)!r}, expected {value!r}")
    records = info.get("binaries")
    if not isinstance(records, dict) or set(records) != set(binaries):
        raise RuntimeError("build-info.json does not list exactly the packaged binaries")
    for name, data in binaries.items():
        record = records[name]
        if not isinstance(record, dict) or record.get("sha256") != digest(data):
            raise RuntimeError(f"build-info.json hash mismatch for {name}; rebuild before packaging")


def check_binary(name: str, path: Path, data: bytes, build: Path) -> None:
    report = inspect_elf(path)
    errors = validate(report, require_sdl=name == GAME_BINARY, max_glibc=MAX_GLIBC, require_stripped=True)
    if errors:
        raise RuntimeError(f"ELF validation failed for {name}: {'; '.join(errors)}")
    needles = {b"build-portmaster", b"_work/sdl2-headers"}
    for root in (ROOT, build):
        needles.update(text.encode("utf-8") for text in (str(root.resolve()), root.resolve().as_posix()))
    for needle in needles:
        if needle in data:
            raise RuntimeError(f"Build path embedded in {name}: {needle!r}")


def check_port_files(files: dict[str, bytes]) -> None:
    for name, data in files.items():
        if data.startswith(b"\xef\xbb\xbf") or b"\r" in data:
            raise RuntimeError(f"{name} must be UTF-8 without BOM and use LF endings")
    metadata = json.loads(files["port.json"])
    if metadata.get("items") != [LAUNCHER, PORT_DIRECTORY] or metadata.get("name") != ARCHIVE_NAME:
        raise RuntimeError("port.json does not match the package layout")
    attributes = metadata.get("attr", {})
    if attributes.get("arch") != ["aarch64"] or attributes.get("rtr") is not False or attributes.get("exp") is not True:
        raise RuntimeError("port.json must describe an experimental aarch64 port that needs game data")
    gameinfo = ElementTree.fromstring(files["gameinfo.xml"])
    if gameinfo.findtext("game/path") != f"./{LAUNCHER}":
        raise RuntimeError("gameinfo.xml does not point to the launcher")
    if gameinfo.findtext("game/image") != f"./{PORT_DIRECTORY}/cover.png":
        raise RuntimeError("gameinfo.xml does not point to the cover")


def check_artwork(name: str, data: bytes) -> None:
    if not data.startswith(b"\x89PNG\r\n\x1a\n") or struct.unpack(">II", data[16:24]) != ARTWORK_SIZES[name]:
        raise RuntimeError(f"{name} must be a PNG file of {ARTWORK_SIZES[name]} pixels")


def collect(build: Path) -> dict[str, bytes]:
    """Read and check every packaged file; keys are paths inside the archive."""
    info_path = build / "build-info.json"
    if not info_path.is_file():
        raise RuntimeError(f"Missing {info_path}; run tools/portmaster/build.py first")
    info = info_path.read_bytes()
    binaries = {name: (build / name).read_bytes() for name in BINARY_NAMES}
    check_build_info(json.loads(info), binaries)
    for name, data in binaries.items():
        check_binary(name, build / name, data, build)

    support = {name: (PORT_DIR / name).read_bytes() for name in (LAUNCHER, *PORT_SUPPORT_FILES)}
    check_port_files(support)

    placeholder = "PUT_GAME_DATA_HERE.txt"
    files = {name: data for name, data in support.items() if name != placeholder}
    files[f"{PORT_DIRECTORY}/data/{placeholder}"] = support[placeholder]
    # gameinfo.xml points at the cover in the port folder: PortMaster copies it, and the
    # screenshot beside it, to the artwork of the front-end.
    for name in ARTWORK_SIZES:
        data = (PORT_DIR / name).read_bytes()
        check_artwork(name, data)
        files[name] = files[f"{PORT_DIRECTORY}/{name}"] = data
    for name, data in binaries.items():
        files[f"{PORT_DIRECTORY}/{PACKAGED_BINARY_NAMES[name]}"] = data
    licenses = f"{PORT_DIRECTORY}/licenses"
    for name in LICENSE_FILES:
        files[f"{licenses}/{name}"] = (ROOT / "licenses" / name).read_bytes()
    files[f"{licenses}/THIRD_PARTY_NOTICES.md"] = (ROOT / "THIRD_PARTY_NOTICES.md").read_bytes()
    files[f"{licenses}/BUILD-INFO.json"] = info
    files[f"{PORT_DIRECTORY}/SHA256SUMS"] = "".join(
        f"{digest(data)}  {PACKAGED_BINARY_NAMES[name]}\n" for name, data in sorted(binaries.items())
    ).encode("ascii")
    return files


def check_layout(files: dict[str, bytes]) -> None:
    unexpected = sorted(set(files) - PACKAGE_FILE_ALLOWLIST)
    missing = sorted(PACKAGE_FILE_ALLOWLIST - set(files))
    if unexpected or missing:
        raise RuntimeError(f"Package layout mismatch; unexpected: {unexpected}, missing: {missing}")


def write_archive(files: dict[str, bytes], path: Path) -> None:
    """Write the same bytes for the same input, on every system."""
    check_layout(files)
    entries = {f"{name}/": None for name in PACKAGE_DIRECTORY_ALLOWLIST} | files
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as bundle:
        for name in sorted(entries):
            data = entries[name]
            entry = zipfile.ZipInfo(name, date_time=FIXED_ZIP_TIMESTAMP)
            entry.create_system = 3
            if data is None:
                entry.external_attr = (0o040755 << 16) | 0x10
                bundle.writestr(entry, b"")
            else:
                entry.external_attr = (0o100755 if name in EXECUTABLE_FILES else 0o100644) << 16
                bundle.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    with zipfile.ZipFile(path) as bundle:
        if bundle.testzip() is not None or set(bundle.namelist()) != set(entries):
            raise RuntimeError("ZIP integrity check failed")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build-portmaster")
    parser.add_argument("--output", type=Path, default=ROOT / "dist")
    parser.add_argument("--allow-wip", action="store_true", help="Required: the port has not been tested on a console")
    parser.add_argument("--overwrite", action="store_true")
    args = parser.parse_args(argv)
    if not args.allow_wip:
        parser.error("the port has not been tested on a console; use --allow-wip to package it anyway")
    archive = args.output / ARCHIVE_NAME
    if archive.exists() and not args.overwrite:
        parser.error(f"{archive} exists; pass --overwrite to replace it")
    partial = archive.with_name(archive.name + ".part")
    try:
        files = collect(args.build_dir.resolve())
        args.output.mkdir(parents=True, exist_ok=True)
        write_archive(files, partial)
        os.replace(partial, archive)
        checksum = digest(archive.read_bytes())
        archive.with_name(archive.name + ".sha256").write_text(
            f"{checksum}  {archive.name}\n", encoding="ascii", newline="\n"
        )
    except (OSError, RuntimeError, ValueError, struct.error, ElementTree.ParseError, zipfile.BadZipFile) as error:
        partial.unlink(missing_ok=True)
        print(f"error: {error}", file=sys.stderr)
        return 1
    print(f"WIP package: {archive}")
    print(f"SHA-256: {checksum}")
    print("No original game data is included. Hardware testing is still required.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
