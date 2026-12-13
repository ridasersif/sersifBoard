#!/usr/bin/env python3
"""Package the jhbuild gtk/inst prefix into a relocatable macOS dependency archive."""

import argparse
import shutil
import subprocess
import sys
import tempfile
import types
from pathlib import Path
from typing import List, Optional

SPLIT_CHUNK_BYTES = 50 * 1024 * 1024

REQUIRED_FILES = [
    "bin/cmake",
    "bin/ctest",
    "bin/pkgconf",
    "bin/gettext",
    "bin/gettext.sh",
    "bin/xgettext",
    "bin/msgmerge",
    "bin/msgfmt",
    "bin/msgcat",
    "bin/gdk-pixbuf-query-loaders",
    "bin/gtk-query-immodules-3.0",
]

OPTIONAL_FILES = [
    "bin/pkg-config",
    "bin/gtk3-demo",
    "bin/glib-compile-resources",
]

REQUIRED_DIRS = [
    "share/pkgconfig",
    "lib",
    "include",
    "share/glib-2.0/schemas",
    "share/locale",
    "share/themes",
    "share/icons",
    "share/gtksourceview-4",
    "share/lua",
    "share/poppler",
]


def parse_args(argv: Optional[List[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Package jhbuild gtk/inst dependencies into a tarball."
    )
    parser.add_argument(
        "-s",
        "--source",
        type=Path,
        default=Path.home() / "gtk" / "inst",
        help="Path to the gtk/inst prefix (default: ~/gtk/inst)",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        required=True,
        help="Output archive path (e.g., sersifboard-macos-deps.tar.gz)",
    )
    parser.add_argument(
        "--zstd",
        action="store_true",
        help="Compress using zstd instead of gzip",
    )
    parser.add_argument(
        "--split",
        action="store_true",
        help="Split output archive into 50 MB chunks",
    )
    return parser.parse_args(argv)


def _exists_or_symlink(path: Path) -> bool:
    return path.exists() or path.is_symlink()


def copy_file(src_root: Path, dst_root: Path, rel_path: str) -> None:
    src = src_root / rel_path
    dst = dst_root / rel_path
    if not _exists_or_symlink(src):
        raise FileNotFoundError(f"Required file not found: {src}")
    if src.is_dir() and not src.is_symlink():
        raise IsADirectoryError(f"Expected file but found directory: {src}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst, follow_symlinks=False)


def copy_dir(src_root: Path, dst_root: Path, rel_path: str) -> None:
    src = src_root / rel_path
    dst = dst_root / rel_path
    if not src.exists():
        raise FileNotFoundError(f"Required directory not found: {src}")
    if not src.is_dir():
        raise NotADirectoryError(f"Expected directory but found file: {src}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copytree(src, dst, symlinks=True, dirs_exist_ok=True)


def stage_prefix(source: Path, stage_inst: Path) -> None:
    stage_inst.mkdir(parents=True, exist_ok=True)

    for rel_file in REQUIRED_FILES:
        copy_file(source, stage_inst, rel_file)

    for rel_file in OPTIONAL_FILES:
        if _exists_or_symlink(source / rel_file):
            copy_file(source, stage_inst, rel_file)

    cmake_dirs = sorted(source.glob("share/cmake-*"))
    if len(cmake_dirs) != 1 or not cmake_dirs[0].is_dir():
        raise RuntimeError(
            f"Expected exactly one share/cmake-* directory in {source}, found {len(cmake_dirs)}"
        )
    copy_dir(source, stage_inst, cmake_dirs[0].relative_to(source).as_posix())

    gettext_entries = sorted(source.glob("share/gettext*"))
    if not gettext_entries:
        raise FileNotFoundError(f"Expected at least one share/gettext* entry in {source}")
    for entry in gettext_entries:
        rel = entry.relative_to(source).as_posix()
        if entry.is_dir() and not entry.is_symlink():
            copy_dir(source, stage_inst, rel)
        else:
            copy_file(source, stage_inst, rel)

    for rel_dir in REQUIRED_DIRS:
        copy_dir(source, stage_inst, rel_dir)

    staged_lib = stage_inst / "lib"
    for python_dir in staged_lib.glob("python3.*"):
        if python_dir.is_dir() and not python_dir.is_symlink():
            shutil.rmtree(python_dir)
        elif _exists_or_symlink(python_dir):
            python_dir.unlink()


def split_file(path: Path, chunk_size: int = SPLIT_CHUNK_BYTES) -> List[Path]:
    parts: List[Path] = []
    with path.open("rb") as src:
        index = 0
        while True:
            chunk = src.read(chunk_size)
            if not chunk:
                break
            part_path = path.parent / f"{path.name}.part{index:03d}"
            part_path.write_bytes(chunk)
            parts.append(part_path)
            index += 1
    path.unlink()
    return parts


def create_archive(stage_root: Path, output_path: Path, use_zstd: bool) -> None:
    if use_zstd:
        cmd = [
            "tar",
            "-C",
            str(stage_root),
            "--use-compress-program",
            "zstd",
            "-cf",
            str(output_path),
            "gtk",
        ]
    else:
        cmd = [
            "tar",
            "-C",
            str(stage_root),
            "-z",
            "-cf",
            str(output_path),
            "gtk",
        ]
    subprocess.run(cmd, check=True)


def main(argv: Optional[List[str]] = None) -> int:
    args = parse_args(argv)
    config = types.SimpleNamespace(
        source=args.source,
        output=args.output.resolve(),
        use_zstd=args.zstd,
        split=args.split,
    )

    if not config.source.exists() or not config.source.is_dir():
        print(f"Error: source directory does not exist: {config.source}", file=sys.stderr)
        return 1

    if not config.output.parent.exists():
        print(
            f"Error: output parent directory does not exist: {config.output.parent}",
            file=sys.stderr,
        )
        return 1

    if config.use_zstd and shutil.which("zstd") is None:
        print("Error: --zstd requested, but 'zstd' executable was not found in PATH.", file=sys.stderr)
        return 1

    with tempfile.TemporaryDirectory(prefix="sersifboard-macos-deps-") as tmpdir:
        tmp_path = Path(tmpdir)
        stage_inst = tmp_path / "gtk" / "inst"
        stage_prefix(config.source, stage_inst)
        create_archive(tmp_path, config.output, config.use_zstd)

    if config.split:
        parts = split_file(config.output)
        print(f"Created {len(parts)} split archive parts for {config.output.name}")
    else:
        print(f"Created archive: {config.output}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
