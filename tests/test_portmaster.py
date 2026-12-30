"""Checks the PortMaster package rules with stand-in binaries, and the real build when there is one."""

from __future__ import annotations

import contextlib
import io
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tools" / "portmaster"))

import package  # noqa: E402
import portmaster_common as common  # noqa: E402

REAL_BUILD = ROOT / "build-portmaster"


def find_bash() -> str | None:
    """Full path of a usable bash. On Windows, a bare "bash" can start the WSL launcher in System32."""
    if sys.platform != "win32":
        return shutil.which("bash")
    git = shutil.which("git")
    if git:
        for directory in Path(git).resolve().parents:
            candidate = directory / "bin" / "bash.exe"
            if candidate.is_file():
                return str(candidate)
    return None


BASH = find_bash()


def build_info(binaries: dict[str, bytes]) -> dict[str, object]:
    return {
        "schema_version": 1,
        "target": common.TARGET,
        "build_type": "Release",
        "zig_version": common.ZIG_VERSION,
        "sdl_headers_sha256": common.SDL_SHA256,
        "stripped": True,
        "runtime_linkage": common.RUNTIME_LINKAGE,
        "license_files": list(common.LICENSE_FILES),
        "binaries": {name: {"sha256": package.digest(data)} for name, data in binaries.items()},
    }


class PackageTests(unittest.TestCase):
    def setUp(self) -> None:
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.build = self.root / "build"
        self.build.mkdir()
        self.binaries = {name: f"stand-in for {name}".encode() for name in common.BINARY_NAMES}
        for name, data in self.binaries.items():
            (self.build / name).write_bytes(data)
        self.write_info(build_info(self.binaries))

    def write_info(self, info: object) -> None:
        (self.build / "build-info.json").write_text(json.dumps(info), encoding="utf-8")

    def run_package(self, *options: str, output: str = "dist", elf_errors: tuple[str, ...] = ()) -> tuple[int, str]:
        """Runs the tool; only the ELF inspection of the stand-in binaries is replaced."""
        messages = io.StringIO()
        with (
            mock.patch.object(package, "inspect_elf", return_value={}),
            mock.patch.object(package, "validate", return_value=list(elf_errors)),
            contextlib.redirect_stdout(messages),
            contextlib.redirect_stderr(messages),
        ):
            code = package.main(["--build-dir", str(self.build), "--output", str(self.root / output), *options])
        return code, messages.getvalue()

    def test_package_holds_exactly_the_allowlist(self) -> None:
        code, messages = self.run_package("--allow-wip")
        self.assertEqual(code, 0, messages)
        with zipfile.ZipFile(self.root / "dist" / common.ARCHIVE_NAME) as bundle:
            names = [entry.filename for entry in bundle.infolist()]
            files = {name for name in names if not name.endswith("/")}
            self.assertEqual(len(names), len(set(names)))
            self.assertEqual(files, common.PACKAGE_FILE_ALLOWLIST)
            for entry in bundle.infolist():
                executable = entry.external_attr >> 16 & 0o111 != 0
                self.assertEqual(executable, entry.is_dir() or entry.filename in common.EXECUTABLE_FILES, entry.filename)
            sums = bundle.read(f"{common.PORT_DIRECTORY}/SHA256SUMS").decode()
            for name, data in self.binaries.items():
                self.assertIn(f"{package.digest(data)}  {common.PACKAGED_BINARY_NAMES[name]}\n", sums)

    def test_package_is_reproducible(self) -> None:
        for output in ("first", "second"):
            code, messages = self.run_package("--allow-wip", output=output)
            self.assertEqual(code, 0, messages)
        first, second = ((self.root / name / common.ARCHIVE_NAME).read_bytes() for name in ("first", "second"))
        self.assertEqual(first, second)

    def test_requires_explicit_options(self) -> None:
        with self.assertRaises(SystemExit):
            self.run_package()
        self.assertEqual(self.run_package("--allow-wip")[0], 0)
        with self.assertRaises(SystemExit):
            self.run_package("--allow-wip")
        self.assertEqual(self.run_package("--allow-wip", "--overwrite")[0], 0)

    def assert_rejected(self, expected: str, **options: tuple[str, ...]) -> None:
        code, messages = self.run_package("--allow-wip", **options)
        self.assertEqual(code, 1)
        self.assertIn(expected, messages)
        self.assertFalse((self.root / "dist" / common.ARCHIVE_NAME).exists())

    def test_rejects_changed_binaries(self) -> None:
        (self.build / common.GAME_BINARY).write_bytes(b"something else")
        self.assert_rejected("hash mismatch")

    def test_rejects_other_builds(self) -> None:
        for key, value in (
            ("target", "x86_64-linux-gnu"),
            ("build_type", "Debug"),
            ("zig_version", "0.15.0"),
            ("stripped", False),
            ("license_files", []),
            ("binaries", {}),
        ):
            with self.subTest(key=key):
                self.write_info(build_info(self.binaries) | {key: value})
                self.assert_rejected("build-info.json")
        self.write_info([])
        self.assert_rejected("build-info.json")
        (self.build / "build-info.json").unlink()
        self.assert_rejected("build-info.json")

    def test_rejects_invalid_elf(self) -> None:
        self.assert_rejected("needs a newer glibc", elf_errors=("needs a newer glibc",))

    def test_rejects_build_paths(self) -> None:
        self.binaries[common.DATA_BINARY] = b"\0" + ROOT.as_posix().encode() + b"/src\0"
        (self.build / common.DATA_BINARY).write_bytes(self.binaries[common.DATA_BINARY])
        self.write_info(build_info(self.binaries))
        self.assert_rejected("Build path embedded")

    def test_layout_rejects_anything_else(self) -> None:
        files = dict.fromkeys(common.PACKAGE_FILE_ALLOWLIST, b"")
        package.check_layout(files)
        with self.assertRaises(RuntimeError):
            package.check_layout(files | {f"{common.PORT_DIRECTORY}/data/JJFILE1.EXE": b""})
        files.pop(common.LAUNCHER)
        with self.assertRaises(RuntimeError):
            package.check_layout(files)

    def test_port_files(self) -> None:
        files = {name: (common.PORT_DIR / name).read_bytes() for name in (common.LAUNCHER, *common.PORT_SUPPORT_FILES)}
        package.check_port_files(files)
        with self.assertRaises(RuntimeError):
            package.check_port_files(files | {common.LAUNCHER: files[common.LAUNCHER].replace(b"\n", b"\r\n")})
        launcher = files[common.LAUNCHER].decode()
        for name in common.PACKAGED_BINARY_NAMES.values():
            self.assertIn(f"$GAMEDIR/{name}", launcher)
        self.assertIn(f'GAMEDIR="/$directory/ports/{common.PORT_DIRECTORY}"', launcher)
        self.assertIn('--saves "$CONFDIR"', launcher)
        # The exit hotkey of the console, started before the game. With -c, gptokeyb would type keys too.
        hotkey = '$GPTOKEYB "jill-recomp.aarch64" &\n'
        self.assertIn(hotkey, launcher)
        self.assertLess(launcher.index(hotkey), launcher.index('"$GAMEDIR/jill-recomp.aarch64" --data'))

    def test_artwork(self) -> None:
        for name in common.ARTWORK_SIZES:
            data = (common.PORT_DIR / name).read_bytes()
            package.check_artwork(name, data)
            with self.assertRaises(RuntimeError):
                package.check_artwork(name, data[:16] + bytes(8) + data[24:])
            with self.assertRaises(RuntimeError):
                package.check_artwork(name, b"")

    def test_licenses_exist(self) -> None:
        for name in common.LICENSE_FILES:
            self.assertGreater((ROOT / "licenses" / name).stat().st_size, 100, name)

    @unittest.skipUnless(BASH, "bash is not available")
    def test_launcher_syntax(self) -> None:
        launcher = (common.PORT_DIR / common.LAUNCHER).read_bytes()
        subprocess.run([BASH, "-n"], input=launcher, check=True)

    @unittest.skipUnless((REAL_BUILD / "build-info.json").is_file(), "no PortMaster build")
    def test_real_build(self) -> None:
        try:
            import elftools  # noqa: F401
        except ImportError:
            self.skipTest("pyelftools is not installed")
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()) as errors:
            code = package.main(["--allow-wip", "--build-dir", str(REAL_BUILD), "--output", str(self.root / "real")])
        self.assertEqual(code, 0, errors.getvalue())


if __name__ == "__main__":
    unittest.main()
