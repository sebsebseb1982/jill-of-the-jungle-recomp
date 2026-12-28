#!/usr/bin/env python3
"""Shared, Jill-specific constants for the PortMaster build and package tools."""

from __future__ import annotations

from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PORT_DIR = HERE / "port"

TARGET = "aarch64-linux-gnu.2.28"
ZIG_VERSION = "0.16.0"
SDL_VERSION = "2.0.12"
SDL_SHA256 = "349268f695c02efbc9b9148a70b85e58cefbbf704abd3e91be654db7f1e2c863"
SDL_URL = (
    f"https://github.com/libsdl-org/SDL/releases/download/release-{SDL_VERSION}/"
    f"SDL2-{SDL_VERSION}.tar.gz"
)
MAX_GLIBC = "2.28"

PORT_DIRECTORY = "jill-of-the-jungle"
LAUNCHER = "Jill of the Jungle.sh"
ARCHIVE_NAME = "jill-of-the-jungle-wip.zip"
GAME_BINARY = "jill-recomp"
DATA_BINARY = "jill-data"
BINARY_NAMES = (GAME_BINARY, DATA_BINARY)
PACKAGED_BINARY_NAMES = {
    GAME_BINARY: f"{GAME_BINARY}.aarch64",
    DATA_BINARY: f"{DATA_BINARY}.aarch64",
}

RUNTIME_LICENSE_FILES = (
    "ZIG-LICENSE.txt",
    "LIBCXX-LICENSE.txt",
    "LIBCXXABI-LICENSE.txt",
    "LIBUNWIND-LICENSE.txt",
    "RUNTIME-NOTICE.txt",
)
LICENSE_FILES = tuple(
    sorted((*RUNTIME_LICENSE_FILES, "GPL-3.0-LICENSE.txt", "NUKED-OPL3-LICENSE.txt", "SDL2.txt"))
)
PORT_SUPPORT_FILES = ("port.json", "gameinfo.xml", "README.md", "PUT_GAME_DATA_HERE.txt")
ARTWORK_SIZES = {"cover.png": (400, 300), "screenshot.png": (640, 480)}

# This is an exact allowlist, not a blocklist. In particular, nothing is ever
# gathered from ROOT/data, and no SDL stub, library, other image, or original game
# file can enter the archive implicitly.
PACKAGE_FILE_ALLOWLIST = frozenset(
    {
        LAUNCHER,
        "port.json",
        "gameinfo.xml",
        "README.md",
        *ARTWORK_SIZES,
        *(f"{PORT_DIRECTORY}/{name}" for name in ARTWORK_SIZES),
        f"{PORT_DIRECTORY}/data/PUT_GAME_DATA_HERE.txt",
        f"{PORT_DIRECTORY}/SHA256SUMS",
        f"{PORT_DIRECTORY}/licenses/THIRD_PARTY_NOTICES.md",
        f"{PORT_DIRECTORY}/licenses/BUILD-INFO.json",
        *(
            f"{PORT_DIRECTORY}/{PACKAGED_BINARY_NAMES[name]}"
            for name in BINARY_NAMES
        ),
        *(f"{PORT_DIRECTORY}/licenses/{name}" for name in LICENSE_FILES),
    }
)
PACKAGE_DIRECTORY_ALLOWLIST = frozenset(
    {
        PORT_DIRECTORY,
        f"{PORT_DIRECTORY}/data",
        f"{PORT_DIRECTORY}/conf",
        f"{PORT_DIRECTORY}/licenses",
    }
)
EXECUTABLE_FILES = frozenset(
    {
        LAUNCHER,
        *(f"{PORT_DIRECTORY}/{PACKAGED_BINARY_NAMES[name]}" for name in BINARY_NAMES),
    }
)
FIXED_ZIP_TIMESTAMP = (1980, 1, 1, 0, 0, 0)
RUNTIME_LINKAGE = "static libc++/libc++abi/libunwind/compiler_rt; system SDL2 and glibc"
