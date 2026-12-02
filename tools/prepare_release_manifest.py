#!/usr/bin/env python3
"""Generate a SHA-256 manifest for explicitly selected, final release files.

No network access, uploads, signing or publishing is performed.
Run from the directory containing the final release assets.
"""
import argparse
import hashlib
from pathlib import Path


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", nargs="+", type=Path,
                        help="Final artifacts in the current directory")
    args = parser.parse_args()
    root = Path.cwd().resolve()
    output = root / "SHA256SUMS.txt"
    assets = {}
    for asset in args.assets:
        path = asset.resolve()
        if not path.is_file() or path.parent != root or path == output:
            parser.error(f"Not a release file in the current directory: {asset}")
        if any(c in path.name for c in "\r\n\\"):
            parser.error(f"Unsupported filename: {path.name}")
        if path.name in assets:
            parser.error(f"Duplicate filename: {path.name}")
        assets[path.name] = path
    lines = [f"{sha256(assets[name])}  {name}\n" for name in sorted(assets)]
    with output.open("x", encoding="utf-8", newline="\n") as stream:
        stream.writelines(lines)
    print(f"Wrote {output} ({len(lines)} files)")


if __name__ == "__main__":
    main()
