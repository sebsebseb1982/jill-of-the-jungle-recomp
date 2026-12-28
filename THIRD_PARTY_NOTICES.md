# Third-party notices

## SDL2

SDL2 is used for the window, input, rendering and audio. SDL2 is distributed under the zlib license; the text of the 2.32.10 license is copied in `licenses/SDL2.txt`. For PortMaster, the firmware provides SDL2 and the link stub is never distributed.

## Nuked OPL3

`third_party/nuked-opl3/opl3.c` and `opl3.h` are copied **without modification** from <https://github.com/nukeykt/Nuked-OPL3> (version 1.8, commit `267ec689abd2792469698a85bec1ebb4d57254ce`). Copyright (C) 2013-2020 Nuke.YKT, GNU LGPL 2.1 or later; the text is in `licenses/NUKED-OPL3-LICENSE.txt`. It is linked statically; the complete source code of the project makes it possible to replace it.

## Reused PortMaster tooling

The following files are copied **without modification** from `sebsebseb1982/3d-ultra-minigolf-recomp` (`master` branch, accessed on December 26, 2026), a project under the GNU GPL v3 or later:

- `tools/portmaster/inspect_elf.py`;
- `tools/portmaster/zig-aarch64.cmake`.

Their original source and history are available at <https://github.com/sebsebseb1982/3d-ultra-minigolf-recomp>. The rights remain with the respective contributors. These files and any modifications to them are provided under the same GPL v3 or later terms; the GPL text is included in `LICENSE` and `licenses/GPL-3.0-LICENSE.txt`.

`tools/portmaster/build.py` and `tools/portmaster/package.py` adapt generic parts of that same GPL project: download, verification, stub and toolchain for the former; build information checks and reproducible ZIP writing for the latter. `portmaster_common.py`, the launcher and the Jill metadata are new.

The texts `ZIG-LICENSE.txt`, `LIBCXX-LICENSE.txt`, `LIBCXXABI-LICENSE.txt`, `LIBUNWIND-LICENSE.txt` and `RUNTIME-NOTICE.txt` come from the Zig 0.16.0 distribution and the reference project mentioned above. See `licenses/RUNTIME-NOTICE.txt` for their exact origin.

## Reused update code

`src/core/{archive,json,release,self_update,update_checker}`, `src/platform/{http_get,process}`, `tests/update_tests.cpp` and `tests/make_update_fixtures.py` are adapted from the same `sebsebseb1982/3d-ultra-minigolf-recomp` project (accessed on December 28, 2026), itself based on <https://github.com/sebsebseb1982/crusader-no-remorse-decomp>. Both are by the same author, under the GNU GPL v3 or later.

## libcurl

libcurl is not included. On Linux, the copy of the system is loaded when the player agrees to look for updates.

## Ghidra

Ghidra is a static analysis tool used during development; it is not linked to the reconstructed game and is not included in its packages.

## Original data

No original *Jill of the Jungle* data, music, image, artwork or executable is redistributed by this project, except what is seen in the screenshots of the PortMaster cover (`tools/portmaster/`), whose pictures belong to their owners.
