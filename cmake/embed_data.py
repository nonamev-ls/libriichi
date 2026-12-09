#!/usr/bin/env python3
"""Build-time lookup table helper for libriichi.

Two modes:
  embed <data_dir> <out_dir>
      Generates embedded_tables.hpp and embedded_tables.cpp containing the
      gzipped lookup tables as C++ byte arrays.

  decompress <data_dir> <out_dir>
      Decompresses data/*.bin.gz into <out_dir>/*.bin so standalone C++ unit
      tests can load the lookup tables without zlib or Python.
"""

from __future__ import annotations

import argparse
import gzip
import pathlib
import sys

TABLES = (
    ("agari", "agari.bin.gz"),
    ("shanten_jihai", "shanten_jihai.bin.gz"),
    ("shanten_suhai", "shanten_suhai.bin.gz"),
)


def emit_embed(data_dir: pathlib.Path, out_dir: pathlib.Path) -> None:
    """Generates C++ source and header embedding compressed lookup tables.

    Args:
        data_dir: Directory containing source ``*.bin.gz`` table files.
        out_dir: Destination directory for generated C++ files.
    """
    out_dir.mkdir(parents=True, exist_ok=True)
    hpp_path = out_dir / "embedded_tables.hpp"
    cpp_path = out_dir / "embedded_tables.cpp"

    hpp = """#ifndef LIBRIICHI_EMBEDDED_TABLES_HPP_
#define LIBRIICHI_EMBEDDED_TABLES_HPP_

#include <cstdint>
#include <span>

namespace libriichi::embedded {

std::span<const std::uint8_t> agari_gz();
std::span<const std::uint8_t> shanten_jihai_gz();
std::span<const std::uint8_t> shanten_suhai_gz();

}  // namespace libriichi::embedded

#endif  // LIBRIICHI_EMBEDDED_TABLES_HPP_
"""
    hpp_path.write_text(hpp, encoding="utf-8", newline="\n")

    lines = [
        '#include "embedded_tables.hpp"',
        "",
        "namespace libriichi::embedded {",
        "namespace {",
        "",
    ]
    for name, filename in TABLES:
        raw = (data_dir / filename).read_bytes()
        lines.append(f"alignas(8) const std::uint8_t k_{name}_gz[] = {{")
        for offset in range(0, len(raw), 12):
            chunk = ", ".join(
                f"0x{b:02x}" for b in raw[offset : offset + 12]
            )
            lines.append(f"  {chunk},")
        lines.append("};")
        lines.append("")

    lines.append("}  // namespace")
    lines.append("")
    for name, _ in TABLES:
        lines.extend(
            [
                f"std::span<const std::uint8_t> {name}_gz() {{",
                f"  return {{k_{name}_gz, sizeof(k_{name}_gz)}};",
                "}",
                "",
            ]
        )
    lines.append("}  // namespace libriichi::embedded\n")
    cpp_path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def emit_decompress(data_dir: pathlib.Path, out_dir: pathlib.Path) -> None:
    """Decompresses ``*.bin.gz`` lookup tables for standalone C++ unit tests.

    Args:
        data_dir: Directory containing source ``*.bin.gz`` table files.
        out_dir: Destination directory for raw ``*.bin`` files.
    """
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, filename in TABLES:
        gz_bytes = (data_dir / filename).read_bytes()
        raw = gzip.decompress(gz_bytes)
        (out_dir / f"{name}.bin").write_bytes(raw)


def main(argv: list[str] | None = None) -> int:
    """CLI entry point for build-time table embedding or decompression.

    Args:
        argv: Optional argument list; defaults to ``sys.argv[1:]``.

    Returns:
        Process exit status code (0 on success).
    """
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="mode", required=True)
    for mode in ("embed", "decompress"):
        p = sub.add_parser(mode)
        p.add_argument("data_dir", type=pathlib.Path)
        p.add_argument("out_dir", type=pathlib.Path)
    args = parser.parse_args(argv)
    if args.mode == "embed":
        emit_embed(args.data_dir, args.out_dir)
    else:
        emit_decompress(args.data_dir, args.out_dir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
