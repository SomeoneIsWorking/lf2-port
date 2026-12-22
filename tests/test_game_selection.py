#!/usr/bin/env python3
"""Exercise direct, ZIP, and original-installer setup selections and their refusal paths."""

from __future__ import annotations

import bz2
import os
import shutil
import struct
import subprocess
import sys
import zipfile
import zlib
from pathlib import Path


def program_path(binary: Path, path: Path) -> str:
    """`path` as `binary` names it: Wine shows this machine's files to a Windows program as drive Z."""
    return f"Z:{path}" if binary.suffix == ".exe" else str(path)


def named_path(text: str) -> Path:
    """The file a program named, whichever system it is built for."""
    return Path(text.strip().removeprefix("Z:").replace("\\", "/"))


def user_data(binary: Path, config: Path) -> dict[str, str]:
    return {**os.environ, "LF2_TEST_USER_DATA": program_path(binary, config)}


def run(
    binary: Path,
    selection: Path,
    config: Path,
    expected_success: bool,
    *,
    staged: bool = False,
) -> subprocess.CompletedProcess[str]:
    environment = user_data(binary, config)
    result = subprocess.run(
        [str(binary), *(["--staged"] if staged else []), program_path(binary, selection)],
        text=True,
        capture_output=True,
        env=environment,
        check=False,
    )
    if (result.returncode == 0) != expected_success:
        raise AssertionError(
            f"selection {selection} returned {result.returncode}\nstdout: {result.stdout}\nstderr: {result.stderr}"
        )
    return result


def extracted_files(root: Path) -> dict[Path, bytes]:
    return {
        path.relative_to(root): path.read_bytes()
        for path in root.rglob("*")
        if path.is_file()
    }


def compressed_blob(content: bytes, method: int) -> bytes:
    if method == 1:
        stream = zlib.compress(content)
    elif method == 2:
        stream = bz2.compress(content)
    else:
        raise AssertionError(f"unsupported fixture method {method}")
    return bytes([method]) + stream


def table_entry(name: str, blob: bytes, content: bytes) -> bytes:
    encoded = name.encode("ascii") + b"\0"
    record = bytearray(62 + len(encoded))
    struct.pack_into("<I", record, 0, len(record))
    struct.pack_into("<I", record, 10, len(blob))
    struct.pack_into("<I", record, 18, len(content))
    record[62:] = encoded
    return bytes(record)


def script_record(content: bytes, method: int) -> bytes:
    blob = compressed_blob(content, method)
    return struct.pack("<II", len(blob) + 4, len(content)) + blob + b"\0\0\0\0"


def make_installer(path: Path, files: list[tuple[str, bytes, int, bool]]) -> None:
    table = bytearray(133)
    payload = bytearray()
    for name, content, method, duplicate in files:
        blob = compressed_blob(content, method)
        table.extend(table_entry(name, blob, content))
        if not duplicate:
            payload.extend(blob)

    stub = bytearray(0x200)
    stub[0:2] = b"MZ"
    struct.pack_into("<I", stub, 0x3C, 0x80)
    stub[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", stub, 0x86, 1)
    struct.pack_into("<H", stub, 0x94, 0)
    struct.pack_into("<I", stub, 0x98 + 16, 0x100)
    struct.pack_into("<I", stub, 0x98 + 20, 0x100)

    scripts = b"".join(script_record(f"script-{index}".encode(), 1 + index % 2) for index in range(5))
    scripts += script_record(bytes(table), 1)
    marker_content = b"LF2 payload follows"
    marker = compressed_blob(marker_content, 2)
    marker_span = len(marker) + len(payload)
    marker_header = struct.pack("<II", marker_span, marker_span)
    path.write_bytes(bytes(stub) + b"wwgT" + b"\0" * 6 + scripts + marker_header + marker + payload)


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: test_game_selection.py <binary> <scratch-root>")
    binary = Path(sys.argv[1]).resolve()
    root = Path(sys.argv[2]).resolve() / "game-selection"
    if root.exists():
        shutil.rmtree(root)
    source = root / "source"
    config = root / "config"
    source.mkdir(parents=True)

    executable = source / "lf2.exe"
    executable.write_bytes(b"fixture")
    data = source / "data"
    data.mkdir()
    (data / "data.txt").write_text("file: data/fixture.dat\n", encoding="ascii")
    (data / "fixture.dat").write_bytes(b"asset")
    direct = run(binary, executable, config, True)
    assert named_path(direct.stdout) == executable
    directory = run(binary, source, config, True)
    assert named_path(directory.stdout) == executable

    nested = root / "nested.zip"
    with zipfile.ZipFile(nested, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("Install/LF2/lf2.exe", b"fixture")
        archive.writestr("Install/LF2/data/data.txt", b"file: data/fixture.dat\n")
        archive.writestr("Install/LF2/data/fixture.dat", b"asset")
    nested_result = run(binary, nested, config, True)
    assert named_path(nested_result.stdout).name.lower() == "lf2.exe"
    assert named_path(nested_result.stdout).is_file()
    repeated_result = run(binary, nested, config, True)
    assert named_path(repeated_result.stdout) == named_path(nested_result.stdout)
    assert not list(config.rglob("*.preparing"))
    assert not list(config.rglob("*.previous"))

    accepted = named_path(nested_result.stdout)
    with zipfile.ZipFile(nested, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("Broken/LF2/lf2.exe", b"fixture")
        archive.writestr("Broken/LF2/data/data.txt", b"file: data/missing.dat\n")
    assert "missing game data" in run(binary, nested, config, False).stderr
    assert accepted.read_bytes() == b"fixture"
    assert not list(config.rglob("*.preparing"))
    assert not list(config.rglob("*.previous"))

    duplicate = root / "duplicate.zip"
    with zipfile.ZipFile(duplicate, "w") as archive:
        archive.writestr("one/lf2.exe", b"one")
        archive.writestr("two/LF2.EXE", b"two")
    assert "more than one" in run(binary, duplicate, config, False).stderr

    traversal = root / "traversal.zip"
    with zipfile.ZipFile(traversal, "w") as archive:
        archive.writestr("../lf2.exe", b"fixture")
    assert "unsafe path" in run(binary, traversal, config, False).stderr

    oversized = root / "oversized.zip"
    with oversized.open("wb") as archive:
        archive.seek(512 * 1024 * 1024)
        archive.write(b"\0")
    assert "compressed byte limit" in run(binary, oversized, config, False).stderr

    installer_manifest = b"file: data/fixture.dat\nfile: data/copy.dat\n"
    installer_files = [
        ("lf2.exe", b"fixture", 1, False),
        ("data\\data.txt", installer_manifest, 2, False),
        ("data\\fixture.dat", b"asset", 2, False),
        ("data\\copy.dat", b"asset", 2, True),
    ]
    installer = root / "LF2_v2.0a.exe"
    make_installer(installer, installer_files)
    installer_result = run(binary, installer, config, True)
    installed_executable = named_path(installer_result.stdout)
    assert installed_executable.read_bytes() == b"fixture"
    assert (installed_executable.parent / "data" / "copy.dat").read_bytes() == b"asset"

    python_extract = root / "python-extract"
    python_temp = root / "python-temp"
    python_extract.mkdir()
    python_temp.mkdir()
    python_environment = dict(os.environ)
    python_environment["TMPDIR"] = str(python_temp)
    subprocess.run(
        [
            sys.executable,
            str(Path(__file__).resolve().parents[1] / "tools" / "extract_game.py"),
            str(installer),
            str(python_extract),
        ],
        env=python_environment,
        check=True,
        capture_output=True,
        text=True,
    )
    assert extracted_files(python_extract) == extracted_files(installed_executable.parent)

    staged_root = root / "android-staging"
    staged_root.mkdir()
    staged_installer = staged_root / "installer.exe"
    shutil.copy2(installer, staged_installer)
    staged_result = run(binary, staged_installer, config, True, staged=True)
    staged_executable = named_path(staged_result.stdout)
    assert staged_executable.parent == staged_root / "prepared"
    assert staged_executable.read_bytes() == b"fixture"

    aliased_staged_root = root / "android-staging-alias"
    aliased_staged_root.symlink_to(staged_root, target_is_directory=True)
    aliased_staged_result = run(binary, aliased_staged_root / "installer.exe", config, True, staged=True)
    aliased_staged_executable = named_path(aliased_staged_result.stdout)
    assert aliased_staged_executable.resolve() == (staged_root / "prepared" / "lf2.exe").resolve()
    assert aliased_staged_executable.read_bytes() == b"fixture"

    staged_zip_root = root / "android-zip-staging"
    staged_zip_root.mkdir()
    staged_zip = staged_zip_root / "game.zip"
    with zipfile.ZipFile(staged_zip, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("Install/LF2/lf2.exe", b"fixture")
        archive.writestr("Install/LF2/data/data.txt", b"file: data/fixture.dat\n")
        archive.writestr("Install/LF2/data/fixture.dat", b"asset")
    staged_zip_result = run(binary, staged_zip, config, True, staged=True)
    staged_zip_executable = named_path(staged_zip_result.stdout)
    assert staged_zip_executable.parent == staged_zip_root / "prepared" / "Install" / "LF2"
    assert staged_zip_executable.read_bytes() == b"fixture"

    source = root / "copied-from"
    (source / "data").mkdir(parents=True)
    (source / "recording").mkdir()
    (source / "lf2.exe").write_bytes(b"fixture")
    (source / "data" / "data.txt").write_bytes(b"file: data/fixture.dat\n")
    (source / "data" / "fixture.dat").write_bytes(b"asset")
    (source / "data" / "control.txt").write_bytes(b"original")
    (source / "data" / "fixture.dat").chmod(0o444)
    kept = root / "launcher" / "game"
    kept.parent.mkdir()

    def copy(expected: int) -> None:
        result = subprocess.run([str(binary), "--copy", program_path(binary, source / "lf2.exe"),
                                 program_path(binary, kept)], env=user_data(binary, config), check=False)
        assert result.returncode == expected

    copy(0)
    assert os.access(kept / "data" / "fixture.dat", os.W_OK)
    (kept / "data" / "control.txt").write_bytes(b"player's")
    (kept / "recording" / "mine.lfr").write_bytes(b"match")
    copy(0)
    assert (kept / "data" / "control.txt").read_bytes() == b"player's"
    assert (kept / "recording" / "mine.lfr").read_bytes() == b"match"
    assert (source / "data" / "control.txt").read_bytes() == b"original"
    assert not (source / "recording" / "mine.lfr").exists()
    (source / "lf2.exe").write_bytes(b"another")
    copy(1)
    assert (kept / "lf2.exe").read_bytes() == b"fixture"

    # A launcher's empty folder starts from what the player already has, and never takes it twice.
    (source / "lf2.exe").write_bytes(b"fixture")
    played = root / "played-before"
    (played / "data").mkdir(parents=True)
    (played / "recording").mkdir()
    (played / "data" / "control.txt").write_bytes(b"my keys")
    (played / "recording" / "old.lfr").write_bytes(b"old match")
    first = root / "launcher-first" / "game"
    first.parent.mkdir()
    for _ in range(2):
        subprocess.run([str(binary), "--copy", program_path(binary, source / "lf2.exe"), program_path(binary, first),
                        program_path(binary, played)], env=user_data(binary, config), check=True)
        assert (first / "recording" / "old.lfr").read_bytes() == b"old match"
        (played / "data" / "control.txt").write_bytes(b"changed since")
        assert (first / "data" / "control.txt").read_bytes() == b"my keys"
    assert (played / "recording" / "old.lfr").read_bytes() == b"old match"

    base = config / "Library" / "Application Support" if sys.platform == "darwin" else config
    own = base / "lf2-port" / "lf2.cfg"
    own.parent.mkdir(parents=True, exist_ok=True)
    own.write_bytes(b"lighting=off\ngame_dir=/somewhere\n")
    environment = user_data(binary, config)
    folder = root / "launcher-settings"
    folder.mkdir()

    def bring(directory: Path) -> None:
        subprocess.run([str(binary), "--bring-settings", program_path(binary, directory)], env=environment, check=True)

    bring(folder)
    assert (folder / "lf2.cfg").read_bytes() == own.read_bytes()
    assert [entry.name for entry in folder.iterdir()] == ["lf2.cfg"]
    (folder / "lf2.cfg").write_bytes(b"lighting=on\n")
    bring(folder)
    assert (folder / "lf2.cfg").read_bytes() == b"lighting=on\n"
    assert own.read_bytes() == b"lighting=off\ngame_dir=/somewhere\n"
    in_use = root / "launcher-in-use"
    (in_use / "game").mkdir(parents=True)
    bring(in_use)
    assert not (in_use / "lf2.cfg").exists()

    unsafe_installer = root / "unsafe-installer.exe"
    make_installer(unsafe_installer, [("../lf2.exe", b"fixture", 1, False)])
    assert "unsafe file path" in run(binary, unsafe_installer, config, False).stderr
    assert installed_executable.read_bytes() == b"fixture"

    truncated_installer = root / "truncated-installer.exe"
    truncated_installer.write_bytes(installer.read_bytes()[:-1])
    assert "could not be used" in run(binary, truncated_installer, config, False).stderr
    assert installed_executable.read_bytes() == b"fixture"

    print(
        "game selection: direct, ZIP, and zlib/bzip2 installer imports accepted; native/Python extraction "
        "matched; invalid replacements preserved; duplicate, traversal, truncation, and budget checks passed"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
