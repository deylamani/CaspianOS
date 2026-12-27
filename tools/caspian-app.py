#!/usr/bin/env python3
"""Validate, pack, inspect, and safely unpack source-only Caspian app bundles."""

import argparse
import io
import json
import re
import stat
import sys
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

FORMAT = "CAPP/1"
MANIFEST = "caspian-app.json"
MAX_SOURCE_FILES = 32
MAX_SOURCE_SIZE = 1 << 20
MAX_TOTAL_SIZE = 8 << 20
MAX_BUNDLE_SIZE = 16 << 20
APP_ID_RE = re.compile(r"[a-z0-9][a-z0-9._-]{0,30}\Z")
VERSION_RE = re.compile(r"[A-Za-z0-9][A-Za-z0-9.+_-]{0,30}\Z")
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".rs"}
IMPLEMENTATION_SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".rs"}


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate manifest key: {key}")
        result[key] = value
    return result


def _safe_member_name(name):
    if not isinstance(name, str) or not name or "\\" in name:
        raise ValueError("invalid source path")
    path = PurePosixPath(name)
    if path.is_absolute() or any(part in ("", ".", "..") for part in name.split("/")):
        raise ValueError(f"unsafe source path: {name}")
    if name == MANIFEST:
        return name
    if path.suffix.lower() not in SOURCE_SUFFIXES:
        raise ValueError(f"unsupported source file type: {name}")
    return name


def _parse_manifest(raw):
    if len(raw) > 65536:
        raise ValueError("manifest exceeds 64 KiB")
    try:
        manifest = json.loads(raw.decode("utf-8"), object_pairs_hook=_unique_object)
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise ValueError(f"invalid UTF-8 JSON manifest: {exc}") from exc
    if not isinstance(manifest, dict):
        raise ValueError("manifest must be a JSON object")
    required = {"format", "id", "version", "title", "abi", "sources"}
    if set(manifest) != required:
        raise ValueError("manifest fields must be exactly: " + ", ".join(sorted(required)))
    if manifest["format"] != FORMAT:
        raise ValueError(f"unsupported format (expected {FORMAT})")
    if not isinstance(manifest["id"], str) or not APP_ID_RE.fullmatch(manifest["id"]):
        raise ValueError("id must be 1-31 lowercase letters, digits, '.', '_' or '-'")
    if not isinstance(manifest["version"], str) or not VERSION_RE.fullmatch(manifest["version"]):
        raise ValueError("version must be 1-31 printable ASCII characters")
    title = manifest["title"]
    if not isinstance(title, str) or not title or len(title.encode("utf-8")) > 31:
        raise ValueError("title must be 1-31 bytes to fit the window title")
    if any(ord(c) < 0x20 or ord(c) > 0x7E for c in title):
        raise ValueError("title must contain printable ASCII")
    if type(manifest["abi"]) is not int or manifest["abi"] != 1:
        raise ValueError("only native app ABI version 1 is supported")
    sources = manifest["sources"]
    if not isinstance(sources, list) or not sources or len(sources) > MAX_SOURCE_FILES:
        raise ValueError(f"sources must contain 1-{MAX_SOURCE_FILES} paths")
    if any(not isinstance(path, str) for path in sources):
        raise ValueError("each source path must be a string")
    checked = [_safe_member_name(path) for path in sources]
    if MANIFEST in checked:
        raise ValueError(f"{MANIFEST} cannot be listed as source")
    if len(set(checked)) != len(checked):
        raise ValueError("source paths must be unique")
    if not any(PurePosixPath(path).suffix.lower() in IMPLEMENTATION_SUFFIXES for path in checked):
        raise ValueError("sources must include a C, C++, or Rust implementation file")
    return manifest


def _project_files(project):
    project = Path(project)
    if not project.is_dir():
        raise ValueError(f"project directory not found: {project}")
    manifest_path = project / MANIFEST
    if manifest_path.is_symlink() or not manifest_path.is_file():
        raise ValueError(f"project must contain a regular {MANIFEST}")
    manifest_raw = manifest_path.read_bytes()
    manifest = _parse_manifest(manifest_raw)
    files = {MANIFEST: manifest_raw}
    total = len(manifest_raw)
    for name in manifest["sources"]:
        relative = _safe_member_name(name)
        path = project
        for part in PurePosixPath(relative).parts:
            path = path / part
            if path.is_symlink():
                raise ValueError(f"source path cannot contain symbolic links: {name}")
        if not path.is_file():
            raise ValueError(f"source must be a regular non-symlink file: {name}")
        size = path.stat().st_size
        if size > MAX_SOURCE_SIZE:
            raise ValueError(f"source exceeds 1 MiB: {name}")
        total += size
        if total > MAX_TOTAL_SIZE:
            raise ValueError("project sources and manifest exceed 8 MiB")
        files[relative] = path.read_bytes()
    return manifest, files


def _read_bundle(path):
    bundle = Path(path)
    if not bundle.is_file():
        raise ValueError(f"bundle not found: {bundle}")
    if bundle.stat().st_size > MAX_BUNDLE_SIZE:
        raise ValueError("bundle exceeds 16 MiB")
    try:
        archive = zipfile.ZipFile(bundle, "r")
    except zipfile.BadZipFile as exc:
        raise ValueError(f"invalid CAPP ZIP archive: {exc}") from exc
    with archive:
        infos = archive.infolist()
        if not infos or len(infos) > MAX_SOURCE_FILES + 1:
            raise ValueError("bundle has an invalid member count")
        members = {}
        total = 0
        for info in infos:
            name = _safe_member_name(info.filename)
            if info.is_dir() or name in members:
                raise ValueError(f"duplicate or directory member: {info.filename}")
            mode = info.external_attr >> 16
            if stat.S_ISLNK(mode):
                raise ValueError(f"symbolic links are not allowed: {name}")
            if info.flag_bits & 1:
                raise ValueError(f"encrypted member is not supported: {name}")
            limit = 65536 if name == MANIFEST else MAX_SOURCE_SIZE
            if info.file_size > limit:
                raise ValueError(f"member exceeds size limit: {name}")
            if info.file_size and not info.compress_size:
                raise ValueError(f"invalid compressed size: {name}")
            total += info.file_size
            if total > MAX_TOTAL_SIZE:
                raise ValueError("bundle contents exceed 8 MiB")
            with archive.open(info, "r") as source:
                data = source.read(limit + 1)
            if len(data) != info.file_size:
                raise ValueError(f"truncated or oversized member: {name}")
            members[name] = data
    if MANIFEST not in members:
        raise ValueError(f"bundle is missing {MANIFEST}")
    manifest = _parse_manifest(members[MANIFEST])
    expected = {MANIFEST, *manifest["sources"]}
    if set(members) != expected:
        raise ValueError("bundle members must exactly match the manifest")
    return manifest, members


def _summary(manifest):
    print(f"id: {manifest['id']}")
    print(f"title: {manifest['title']}")
    print(f"version: {manifest['version']}")
    print(f"abi: {manifest['abi']}")
    print(f"sources: {len(manifest['sources'])}")
    print("runtime: source-only; link into the trusted CaspianOS kernel")


def validate(args):
    manifest, _ = _project_files(args.project)
    _summary(manifest)


def pack(args):
    manifest, files = _project_files(args.project)
    output = Path(args.output)
    if output.suffix.lower() != ".capp":
        raise ValueError("output filename must end in .capp")
    if output.exists() and not args.force:
        raise ValueError(f"refusing to overwrite existing file: {output} (use --force)")
    output.parent.mkdir(parents=True, exist_ok=True)
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in [MANIFEST, *sorted(manifest["sources"])]:
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = (stat.S_IFREG | 0o644) << 16
            archive.writestr(info, files[name], compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    packed = buffer.getvalue()
    if len(packed) > MAX_BUNDLE_SIZE:
        raise ValueError("packed bundle exceeds 16 MiB")
    output.write_bytes(packed)
    print(f"Created {output}: {manifest['id']} {manifest['version']}")


def inspect(args):
    manifest, _ = _read_bundle(args.bundle)
    _summary(manifest)


def unpack(args):
    manifest, files = _read_bundle(args.bundle)
    root = Path(args.destination)
    root.mkdir(parents=True, exist_ok=True)
    target = root / manifest["id"]
    if target.exists():
        raise ValueError(f"destination already exists: {target}")
    with tempfile.TemporaryDirectory(prefix=".capp-", dir=root) as temporary:
        staging = Path(temporary) / manifest["id"]
        staging.mkdir()
        for name, data in files.items():
            path = staging.joinpath(*PurePosixPath(name).parts)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        staging.rename(target)
    print(f"Unpacked source project to {target}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    check = sub.add_parser("validate", help="validate a source project directory")
    check.add_argument("project")
    check.set_defaults(func=validate)
    create = sub.add_parser("pack", help="create a source-only .capp bundle")
    create.add_argument("project")
    create.add_argument("output")
    create.add_argument("--force", action="store_true")
    create.set_defaults(func=pack)
    show = sub.add_parser("inspect", help="validate and inspect a .capp bundle")
    show.add_argument("bundle")
    show.set_defaults(func=inspect)
    extract = sub.add_parser("unpack", help="safely unpack source into DESTINATION/APP_ID")
    extract.add_argument("bundle")
    extract.add_argument("destination")
    extract.set_defaults(func=unpack)
    args = parser.parse_args()
    try:
        args.func(args)
    except (OSError, ValueError, zipfile.BadZipFile, RuntimeError) as exc:
        print(f"caspian-app.py: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
