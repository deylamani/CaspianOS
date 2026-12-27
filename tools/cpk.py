#!/usr/bin/env python3
"""Create and inspect CaspianOS CPK/1 packages."""

import argparse
import re
import sys
from pathlib import Path

MAX_CFS_FILE = 1 << 20
NAME_RE = re.compile(r"[A-Za-z0-9._-]{1,31}\Z")


def validate_version(version):
    try:
        encoded = version.encode("ascii")
    except UnicodeEncodeError as exc:
        raise ValueError("version must use printable ASCII") from exc
    if not encoded or len(encoded) > 31 or any(b < 0x21 or b > 0x7E or b == ord("|") for b in encoded):
        raise ValueError("version must be 1-31 printable ASCII characters without '|'")


def parse_size(raw):
    if not raw or any(b < ord("0") or b > ord("9") for b in raw):
        raise ValueError("payload-size must contain decimal digits only")
    return int(raw)


def parse_v1(path):
    data = Path(path).read_bytes()
    if not data or len(data) > MAX_CFS_FILE:
        raise ValueError("package must be between 1 byte and the 1 MiB CaspianFS limit")
    marker = data.find(b"\n\n")
    if marker < 0 or marker > 512:
        raise ValueError("missing or oversized CPK/1 manifest")
    lines = data[:marker].split(b"\n")
    if not lines or lines[0] != b"CPK/1":
        raise ValueError("unsupported package manifest (expected CPK/1)")
    fields = {}
    for line in lines[1:]:
        if b"=" not in line:
            raise ValueError("invalid manifest line")
        key, value = line.split(b"=", 1)
        if key not in (b"name", b"version", b"description", b"payload-size"):
            raise ValueError("unknown manifest field")
        if key in fields:
            raise ValueError("duplicate manifest field")
        fields[key] = value
    if not all(k in fields for k in (b"name", b"version", b"payload-size")):
        raise ValueError("manifest requires name, version, and payload-size")
    try:
        name = fields[b"name"].decode("ascii")
        version = fields[b"version"].decode("ascii")
        description = fields.get(b"description", b"").decode("ascii")
        payload_size = parse_size(fields[b"payload-size"])
    except (UnicodeDecodeError, ValueError) as exc:
        raise ValueError("manifest fields must be valid ASCII and payload-size decimal") from exc
    if not NAME_RE.fullmatch(name):
        raise ValueError("invalid package name")
    validate_version(version)
    if any(ord(c) < 0x20 or ord(c) > 0x7E or c == "|" for c in description):
        raise ValueError("description must contain printable ASCII without '|'")
    payload = data[marker + 2:]
    if payload_size <= 0 or payload_size != len(payload):
        raise ValueError("payload-size does not match the non-empty payload")
    return name, version, description, payload


def create(args):
    if args.name in (".", "..") or not NAME_RE.fullmatch(args.name):
        raise ValueError("invalid package name")
    validate_version(args.version)
    try:
        description = args.description.encode("ascii")
    except UnicodeEncodeError as exc:
        raise ValueError("description must use printable ASCII") from exc
    if any(b < 0x20 or b > 0x7E or b == ord("|") for b in description):
        raise ValueError("description must contain printable ASCII without '|'")
    payload = Path(args.payload).read_bytes()
    if not payload:
        raise ValueError("empty payloads are not installable")
    header = (
        f"CPK/1\nname={args.name}\nversion={args.version}\n"
        f"description={args.description}\npayload-size={len(payload)}\n\n"
    ).encode("ascii")
    data = header + payload
    if len(data) > MAX_CFS_FILE:
        raise ValueError("package exceeds the 1 MiB CaspianFS file limit")
    output = Path(args.output)
    if output.suffix.lower() != ".cpk":
        raise ValueError("output filename must end in .cpk")
    if output.exists() and not args.force:
        raise ValueError(f"refusing to overwrite existing file: {output} (use --force)")
    output.write_bytes(data)
    print(f"Created {output}: {args.name} {args.version}, {len(payload)} payload bytes")


def info(args):
    name, version, description, payload = parse_v1(args.package)
    print(f"name: {name}\nversion: {version}\ndescription: {description}\npayload-size: {len(payload)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    create_cmd = sub.add_parser("create", help="create a CPK/1 package")
    create_cmd.add_argument("name")
    create_cmd.add_argument("version")
    create_cmd.add_argument("description")
    create_cmd.add_argument("payload")
    create_cmd.add_argument("output")
    create_cmd.add_argument("--force", action="store_true")
    create_cmd.set_defaults(func=create)
    info_cmd = sub.add_parser("info", help="validate and display a CPK/1 package")
    info_cmd.add_argument("package")
    info_cmd.set_defaults(func=info)
    args = parser.parse_args()
    try:
        args.func(args)
    except (OSError, ValueError) as exc:
        print(f"cpk.py: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
