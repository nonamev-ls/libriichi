#!/usr/bin/env python
"""Merge the four-player and sanma wheels into one ``libriichi`` wheel.

Both flavors are built from a different upstream crate, so their wheels are
separate by nature: same distribution name, same version, different extension
module inside. Installing one would overwrite the other. This step joins them
into a single wheel holding both extensions:

    libriichi/
      __init__.py          # the facade in python/libriichi/
      _four.cp313-win_amd64.pyd
      _three.cp313-win_amd64.pyd

Usage:

    python scripts/merge_wheels.py --four dist/4p/*.whl --three dist/3p/*.whl -o dist

The script refuses to merge wheels whose tags or versions disagree: a wheel
tag is a promise about which interpreter and platform it runs on, and a merged
wheel cannot keep two different promises.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import pathlib
import re
import sys
import zipfile

DIST_INFO = re.compile(r"^(?P<name>[^-]+)-(?P<version>[^-]+)\.dist-info/(?P<rest>.+)$")
WHEEL_TAG = re.compile(r"^Tag: (?P<tag>\S+)$", re.MULTILINE)
EXPECTED_MODULES = {"four": "_four", "three": "_three"}
FACADE = "libriichi/__init__.py"


class MergeError(Exception):
    """Raised when the two wheels cannot be merged into one distribution."""


def read_wheel(
    path: pathlib.Path,
) -> tuple[dict[str, bytes], dict[str, bytes], frozenset[str]]:
    """Split a wheel into payload, metadata, and the set of tags it carries.

    A wheel may legitimately list several ``Tag:`` lines: manylinux builds
    advertise both the PEP 600 tag and the legacy alias (``manylinux_2_17`` and
    ``manylinux2014``), which are the same platform under two names. The two
    inputs have to agree on the whole set, not on a single line.

    Args:
        path: The ``.whl`` file to read.

    Returns:
        ``(payload, metadata, tags)`` where payload and metadata are keyed by
        their path inside the archive.

    Raises:
        MergeError: If the archive has no WHEEL file or lists no tag.
    """
    payload: dict[str, bytes] = {}
    metadata: dict[str, bytes] = {}
    with zipfile.ZipFile(path) as archive:
        for name in archive.namelist():
            if name.endswith("/"):
                continue
            data = archive.read(name)
            if ".dist-info/" in name:
                metadata[name] = data
            else:
                payload[name] = data

    wheel_files = [v for k, v in metadata.items() if k.endswith(".dist-info/WHEEL")]
    if not wheel_files:
        raise MergeError(f"{path.name}: no .dist-info/WHEEL")
    tags = frozenset(WHEEL_TAG.findall(wheel_files[0].decode("utf-8")))
    if not tags:
        raise MergeError(f"{path.name}: the WHEEL file lists no Tag")
    return payload, metadata, tags


def dist_info_name(metadata: dict[str, bytes]) -> str:
    """Return the ``<name>-<version>.dist-info`` directory of a wheel."""
    for name in metadata:
        match = DIST_INFO.match(name)
        if match:
            return f"{match.group('name')}-{match.group('version')}.dist-info"
    raise MergeError("no dist-info directory in the archive")


def module_stem(name: str) -> str:
    """Return the import name of a file inside the package.

    ``libriichi/_four.cp313-win_amd64.pyd`` → ``_four``: the ABI tag belongs to
    the file name, not to the module name.

    Args:
        name: Path inside the wheel.

    Returns:
        The first dot-separated component of the file name.
    """
    return pathlib.PurePosixPath(name).stem.split(".")[0]


def module_of(payload: dict[str, bytes], flavor: str) -> str:
    """Return the extension module path promised by ``flavor``.

    Args:
        payload: Files of the wheel, keyed by archive path.
        flavor: ``"four"`` or ``"three"``.

    Returns:
        The archive path of the extension module.

    Raises:
        MergeError: If the wheel does not actually contain that module.
    """
    suffix = EXPECTED_MODULES[flavor]
    found = [n for n in payload if module_stem(n) == suffix]
    if not found:
        raise MergeError(
            f"the {flavor}-player wheel has no {suffix} extension; "
            f"it holds: {sorted(payload)[:6]}"
        )
    if len(found) > 1:
        raise MergeError(
            f"the {flavor}-player wheel has several {suffix} modules: {found}"
        )
    return found[0]


def _record(
    payload: dict[str, bytes],
    metadata: dict[str, bytes],
    record_name: str,
) -> str:
    """Build a RECORD file listing every member with its sha256 and size.

    Args:
        payload: Wheel payload, keyed by archive path.
        metadata: ``.dist-info`` files, keyed by archive path.
        record_name: The RECORD path itself, whose hash column stays empty.

    Returns:
        The RECORD file contents.
    """
    lines = []
    for name, data in {**payload, **metadata}.items():
        digest = base64.urlsafe_b64encode(hashlib.sha256(data).digest()).rstrip(b"=")
        lines.append(f"{name},sha256={digest.decode()},{len(data)}")
    lines.append(f"{record_name},,")
    return "\n".join(lines) + "\n"


def merge(
    four: pathlib.Path,
    three: pathlib.Path,
    out_dir: pathlib.Path,
) -> pathlib.Path:
    """Write one wheel containing both extensions and return its path.

    Args:
        four: Path to the wheel built from the 4p crate.
        three: Path to the wheel built from the 3p crate.
        out_dir: Directory to write the merged wheel into.

    Returns:
        The merged wheel path.

    Raises:
        MergeError: If the inputs disagree on version, tag, or contents.
    """
    four_payload, four_meta, four_tag = read_wheel(four)
    three_payload, three_meta, three_tag = read_wheel(three)

    if four_tag != three_tag:
        raise MergeError(
            f"tag mismatch: 4p has {sorted(four_tag)}, 3p has {sorted(three_tag)}"
        )

    four_info = dist_info_name(four_meta)
    three_info = dist_info_name(three_meta)
    if four_info != three_info:
        raise MergeError(f"version mismatch: 4p is {four_info}, 3p is {three_info}")

    # Fail early with a readable message if a wheel is mislabeled, rather than
    # shipping a package that only blows up on the user's first import.
    module_of(four_payload, "four")
    module_of(three_payload, "three")

    # Both wheels carry the facade, because each is a complete installable
    # package on its own. Only that file may overlap, and only if it is the
    # same file — differing copies would mean the wheels came from different
    # revisions of this repo.
    overlap = set(four_payload) & set(three_payload)
    for name in sorted(overlap):
        if name != FACADE:
            raise MergeError(f"both wheels ship {name}")
        if four_payload[name] != three_payload[name]:
            raise MergeError(f"the two wheels carry different copies of {name}")

    payload = {**three_payload, **four_payload}
    metadata = {k: v for k, v in four_meta.items() if not k.endswith("/RECORD")}

    out_dir.mkdir(parents=True, exist_ok=True)
    merged = out_dir / four.name
    if merged.exists():
        merged.unlink()

    # RECORD is rebuilt from scratch: the inputs' RECORDs list only their own
    # files, and a wheel whose RECORD does not match its contents is rejected
    # by `pip install --require-hashes` and by some index servers.
    record_name = f"{four_info}/RECORD"
    with zipfile.ZipFile(merged, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, data in payload.items():
            archive.writestr(name, data)
        for name, data in metadata.items():
            archive.writestr(name, data)
        archive.writestr(record_name, _record(payload, metadata, record_name))

    verify(merged, four_tag)
    return merged


def verify(path: pathlib.Path, tags: frozenset[str]) -> None:
    """Re-open a merged wheel and assert it holds both extensions.

    Args:
        path: The merged wheel.
        tags: The tag set the inputs agreed on.

    Raises:
        MergeError: If a module or a tag is missing.
    """
    with zipfile.ZipFile(path) as archive:
        names = set(archive.namelist())
        for suffix in EXPECTED_MODULES.values():
            if not any(module_stem(n) == suffix for n in names):
                raise MergeError(f"{path.name}: merged wheel is missing {suffix}")
        if FACADE not in names:
            raise MergeError(f"{path.name}: merged wheel is missing the facade")
        wheel_file = next(n for n in names if n.endswith(".dist-info/WHEEL"))
        written = frozenset(WHEEL_TAG.findall(archive.read(wheel_file).decode("utf-8")))
        if written != tags:
            raise MergeError(
                f"{path.name}: tags changed to {sorted(written)}, "
                f"expected {sorted(tags)}"
            )


def main(argv: list[str] | None = None) -> int:
    """Merge the two wheels named on the command line.

    Args:
        argv: Command-line arguments; defaults to ``sys.argv[1:]``.

    Returns:
        Process exit status.
    """
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--four", required=True, type=pathlib.Path, help="4p wheel")
    parser.add_argument("--three", required=True, type=pathlib.Path, help="3p wheel")
    parser.add_argument(
        "-o", "--out", required=True, type=pathlib.Path, help="output directory"
    )
    args = parser.parse_args(argv)

    try:
        merged = merge(args.four, args.three, args.out)
    except MergeError as error:
        print(f"merge failed: {error}", file=sys.stderr)
        return 1
    print(merged)
    return 0


if __name__ == "__main__":
    sys.exit(main())
