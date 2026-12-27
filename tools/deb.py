#!/usr/bin/env python3
"""Safely inspect Debian .deb metadata without installing or extracting payloads."""

import argparse
import io
import re
import sys
import tarfile
from pathlib import Path

AR_MAGIC = b"!<arch>\n"
AR_HEADER_SIZE = 60
MAX_AR_MEMBERS = 64
MAX_CONTROL_ARCHIVE = 16 << 20
MAX_CONTROL_BYTES = 1 << 20
MAX_CONTROL_MEMBERS = 512
MAX_CONTROL_UNPACKED = 8 << 20
PACKAGE_RE = re.compile(r"[a-z0-9][a-z0-9+.-]*\Z")
ARCH_RE = re.compile(r"[a-z0-9][a-z0-9-]*\Z")
CONTROL_ARCHIVE_RE = re.compile(r"control\.tar(?:\.(?:gz|xz|bz2|zst))?\Z")
DATA_ARCHIVE_RE = re.compile(r"data\.tar(?:\.(?:gz|xz|bz2|zst))?\Z")


def _ar_members(path):
    members = {}
    file_size = path.stat().st_size
    with path.open("rb") as stream:
        if stream.read(len(AR_MAGIC)) != AR_MAGIC:
            raise ValueError("not a Debian ar archive (missing !<arch>\\n)")
        offset = len(AR_MAGIC)
        while offset < file_size:
            if len(members) >= MAX_AR_MEMBERS:
                raise ValueError("ar archive has too many members")
            stream.seek(offset)
            header = stream.read(AR_HEADER_SIZE)
            if len(header) != AR_HEADER_SIZE:
                raise ValueError("truncated ar member header")
            if header[58:60] != b"`\n":
                raise ValueError("invalid ar member trailer")
            try:
                raw_name = header[:16].decode("ascii").strip()
                raw_size = header[48:58].decode("ascii").strip()
            except UnicodeDecodeError as exc:
                raise ValueError("non-ASCII ar header") from exc
            if not raw_name or not raw_size.isdecimal():
                raise ValueError("invalid ar member name or size")
            if raw_name.startswith(("#1/", "/")):
                raise ValueError("GNU/BSD extended ar names are unsupported")
            name = raw_name[:-1] if raw_name.endswith("/") else raw_name
            if not name or name in members:
                raise ValueError(f"empty or duplicate ar member: {name}")
            size = int(raw_size)
            data_offset = offset + AR_HEADER_SIZE
            end = data_offset + size
            next_offset = end + (size & 1)
            if end > file_size or next_offset > file_size:
                raise ValueError(f"truncated ar member: {name}")
            if size & 1:
                stream.seek(end)
                if stream.read(1) != b"\n":
                    raise ValueError(f"invalid ar padding after {name}")
            members[name] = (data_offset, size)
            offset = next_offset
        if offset != file_size:
            raise ValueError("trailing bytes after ar archive")
    return members


def _read_member(path, members, name, limit):
    offset, size = members[name]
    if size > limit:
        raise ValueError(f"{name} exceeds the {limit}-byte inspection limit")
    with path.open("rb") as stream:
        stream.seek(offset)
        data = stream.read(size)
    if len(data) != size:
        raise ValueError(f"truncated ar member: {name}")
    return data


def _safe_tar_path(name):
    if not name or name.startswith("/") or "\\" in name:
        raise ValueError(f"unsafe control archive path: {name!r}")
    parts = name.split("/")
    if any(part == ".." for part in parts):
        raise ValueError(f"unsafe control archive path: {name!r}")
    normalized = [part for part in parts if part not in ("", ".")]
    return "/".join(normalized)


def _read_control(control_data):
    try:
        archive = tarfile.open(fileobj=io.BytesIO(control_data), mode="r|*")
    except (tarfile.TarError, OSError) as exc:
        raise ValueError(f"cannot read control tar archive: {exc}") from exc
    control = None
    total_unpacked = 0
    try:
        with archive:
            for index, member in enumerate(archive):
                if index >= MAX_CONTROL_MEMBERS:
                    raise ValueError("control archive has too many entries")
                normalized = _safe_tar_path(member.name)
                if member.size < 0:
                    raise ValueError(f"invalid tar member size: {member.name}")
                total_unpacked += member.size
                if total_unpacked > MAX_CONTROL_UNPACKED:
                    raise ValueError("control archive exceeds the 8 MiB expanded inspection limit")
                if normalized == "control":
                    if control is not None:
                        raise ValueError("control archive contains multiple control files")
                    if not member.isfile() or member.size > MAX_CONTROL_BYTES:
                        raise ValueError("control must be a regular file no larger than 1 MiB")
                    entry = archive.extractfile(member)
                    if entry is None:
                        raise ValueError("cannot read control file")
                    control = entry.read(MAX_CONTROL_BYTES + 1)
                    if len(control) != member.size:
                        raise ValueError("truncated or oversized control file")
    except (tarfile.TarError, OSError, EOFError) as exc:
        raise ValueError(f"invalid control tar archive: {exc}") from exc
    if control is None:
        raise ValueError("control archive is missing its control file")
    return _parse_control(control)


def _parse_control(raw):
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as exc:
        raise ValueError("control metadata is not valid UTF-8") from exc
    if "\x00" in text:
        raise ValueError("control metadata contains NUL")
    fields = {}
    current = None
    paragraph_ended = False
    for line in text.splitlines():
        if not line:
            if fields:
                paragraph_ended = True
                current = None
            continue
        if paragraph_ended:
            raise ValueError("control metadata contains more than one paragraph")
        if line[0] in " \t":
            if current is None:
                raise ValueError("orphan continuation line in control metadata")
            fields[current] += "\n" + line[1:]
            continue
        match = re.fullmatch(r"([A-Za-z0-9][A-Za-z0-9-]*):[ \t]*(.*)", line)
        if not match:
            raise ValueError(f"invalid control field line: {line!r}")
        current = match.group(1).lower()
        if current in fields:
            raise ValueError(f"duplicate control field: {match.group(1)}")
        fields[current] = match.group(2)
    for key in ("package", "version", "architecture"):
        if not fields.get(key):
            raise ValueError(f"control metadata is missing {key.title()}")
    if not PACKAGE_RE.fullmatch(fields["package"]):
        raise ValueError("invalid Debian Package field")
    if not ARCH_RE.fullmatch(fields["architecture"]):
        raise ValueError("invalid Debian Architecture field")
    if not fields["version"] or any(
        ord(char) < 0x21 or ord(char) > 0x7E for char in fields["version"]
    ):
        raise ValueError("invalid control Version field")
    return fields


def inspect(args):
    path = Path(args.package)
    if not path.is_file():
        raise ValueError(f"package not found: {path}")
    members = _ar_members(path)
    required = {"debian-binary"}
    if not required.issubset(members):
        raise ValueError("Debian archive is missing debian-binary")
    control_names = [name for name in members if CONTROL_ARCHIVE_RE.fullmatch(name)]
    data_names = [name for name in members if DATA_ARCHIVE_RE.fullmatch(name)]
    if len(control_names) != 1 or len(data_names) != 1:
        raise ValueError("expected exactly one control.tar[.gz|.xz|.bz2|.zst] and data.tar archive")
    debian_binary = _read_member(path, members, "debian-binary", 16)
    if debian_binary != b"2.0\n":
        raise ValueError("unsupported debian-binary version (expected 2.0)")
    control_name = control_names[0]
    control_data = _read_member(path, members, control_name, MAX_CONTROL_ARCHIVE)
    fields = _read_control(control_data)
    data_name = data_names[0]
    data_size = members[data_name][1]
    architecture = fields["architecture"]
    if architecture not in ("amd64", "all"):
        arch_status = "architecture does not match CaspianOS x86_64"
    else:
        arch_status = "CPU architecture may match, but the Linux ABI is unsupported"

    print(f"package: {fields['package']}")
    print(f"version: {fields['version']}")
    print(f"architecture: {architecture}")
    print(f"depends: {fields.get('depends', '(none declared)')}")
    print(f"pre-depends: {fields.get('pre-depends', '(none declared)')}")
    print("dependency status: informational only; no Debian resolver is available")
    print(f"control archive: {control_name} ({members[control_name][1]} bytes)")
    print(f"data archive: {data_name} ({data_size} bytes compressed; not extracted)")
    print(f"compatibility: metadata only; {arch_status}")
    print("binary compatibility: Linux ELF, loader, and syscall ABI are unsupported")
    print("installability: rejected; payloads are not imported or executed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    show = sub.add_parser("inspect", help="validate and display .deb metadata without extraction")
    show.add_argument("package")
    show.set_defaults(func=inspect)
    args = parser.parse_args()
    try:
        args.func(args)
    except (OSError, ValueError, tarfile.TarError) as exc:
        print(f"deb.py: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
