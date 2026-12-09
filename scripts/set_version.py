#!/usr/bin/env python3
"""Updates or queries the PEP 440 package version in build metadata files."""

from __future__ import annotations

import argparse
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
PYPROJECT_PATH = ROOT / "pyproject.toml"
CMAKE_PATH = ROOT / "CMakeLists.txt"

_PEP440_RE = re.compile(
    r"^(\d+\.\d+\.\d+)(?:(?:a|b|rc)\d+|\.post\d+|\.dev\d+)?$"
)


def parse_version(raw: str) -> tuple[str, str]:
    """Parses and validates a PEP 440 version string.

    Args:
        raw: Version string, optionally prefixed with ``v``.

    Returns:
        Tuple of ``(pep440_version, numeric_base_xyz)``.

    Raises:
        ValueError: If the version does not match ``X.Y.Z[aN|bN|rcN|.devN]``.
    """
    ver = raw.strip().lstrip("vV")
    m = _PEP440_RE.fullmatch(ver)
    if not m:
        raise ValueError(
            f"invalid PEP 440 version '{raw}'; expected X.Y.Z[aN|bN|rcN|.devN]"
        )
    return ver, m.group(1)


def read_base_version() -> str:
    """Reads the current numeric ``X.Y.Z`` base version from pyproject.toml.

    Returns:
        Numeric ``X.Y.Z`` version string.

    Raises:
        RuntimeError: If ``version = "..."`` cannot be located.
    """
    text = PYPROJECT_PATH.read_text(encoding="utf-8")
    m = re.search(r'(?m)^version\s*=\s*"([^"]+)"\s*$', text)
    if not m:
        raise RuntimeError("project version not found in pyproject.toml")
    _, base = parse_version(m.group(1))
    return base


def apply_version(pep440_ver: str, base_xyz: str) -> None:
    """Writes the PEP 440 version into pyproject.toml and CMakeLists.txt.

    Args:
        pep440_ver: Normalized PEP 440 version string (without leading ``v``).
        base_xyz: Numeric ``X.Y.Z`` version string for CMake ``project()``.
    """
    py_text = PYPROJECT_PATH.read_text(encoding="utf-8").replace("\r\n", "\n")
    py_new, n_py = re.subn(
        r'(?m)^version\s*=\s*"[^"]+"\s*$',
        f'version = "{pep440_ver}"',
        py_text,
        count=1,
    )
    if n_py != 1:
        raise RuntimeError("failed to update version in pyproject.toml")
    PYPROJECT_PATH.write_text(py_new, encoding="utf-8", newline="\n")

    cm_text = CMAKE_PATH.read_text(encoding="utf-8").replace("\r\n", "\n")
    proj_pat = (
        r"(?m)^project\(libriichi VERSION "
        r"[0-9]+\.[0-9]+\.[0-9]+ LANGUAGES CXX\)$"
    )
    cm_new, n_proj = re.subn(
        proj_pat,
        f"project(libriichi VERSION {base_xyz} LANGUAGES CXX)",
        cm_text,
        count=1,
    )
    cm_new, n_pkg = re.subn(
        r'(?m)^set\(LIBRIICHI_PACKAGE_VERSION "[^"]+"(.*)$',
        f'set(LIBRIICHI_PACKAGE_VERSION "{pep440_ver}"\\1',
        cm_new,
        count=1,
    )
    if n_proj != 1 or n_pkg != 1:
        raise RuntimeError("failed to update version in CMakeLists.txt")
    CMAKE_PATH.write_text(cm_new, encoding="utf-8", newline="\n")


def main(argv: list[str] | None = None) -> int:
    """CLI entry point for setting or printing package version metadata.

    Args:
        argv: Optional argument list; defaults to ``sys.argv[1:]``.

    Returns:
        Zero on success, non-zero on validation error.
    """
    parser = argparse.ArgumentParser(
        description="Inspect or update libriichi PEP 440 package version."
    )
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument(
        "version",
        nargs="?",
        help="PEP 440 version to write (e.g. 0.2.0, 0.2.0rc1, 0.1.0.dev5).",
    )
    group.add_argument(
        "--print-base",
        action="store_true",
        help="Print the numeric X.Y.Z base version from pyproject.toml.",
    )
    args = parser.parse_args(argv)

    if args.print_base:
        print(read_base_version())
        return 0

    try:
        pep440_ver, base_xyz = parse_version(args.version)
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    apply_version(pep440_ver, base_xyz)
    return 0


if __name__ == "__main__":
    sys.exit(main())
