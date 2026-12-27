#!/usr/bin/env python3
"""Host-side CaspianFS v1 image utility. Uses only Python's standard library."""
import argparse
import os
import shutil
import struct
import sys
import tempfile
from pathlib import Path

SECTOR = 512
DIR_START = 1
DIR_SECTORS = 16
DATA_START = 17
MAX_FILES = DIR_SECTORS * SECTOR // 64
MAX_FILE = 1 << 20
MAGIC = b"CASPFS01"
SB = struct.Struct("<8sIIIII")
ENTRY = struct.Struct("<32sIIII16s")

class CaspianError(Exception):
    pass

def valid_name(name):
    if not name or len(name) > 31 or name.startswith("/") or name.endswith("/"):
        return False
    for part in name.split("/"):
        if not part or part in (".", ".."):
            return False
    return all(32 <= ord(c) <= 126 and c != ":" for c in name)

def read_image(path):
    p = Path(path)
    if not p.is_file():
        raise CaspianError(f"image not found: {p}")
    f = p.open("rb")
    size = p.stat().st_size
    if size < (DATA_START + 1) * SECTOR or size % SECTOR:
        f.close()
        raise CaspianError("image size is invalid (must be sector-aligned and at least 18 sectors)")
    raw = f.read(SECTOR)
    if len(raw) != SECTOR:
        f.close()
        raise CaspianError("cannot read superblock")
    magic, version, total, ds, dsecs, data = SB.unpack_from(raw)
    actual = size // SECTOR
    if (magic != MAGIC or version != 1 or ds != DIR_START or
        dsecs != DIR_SECTORS or data != DATA_START or
        total <= DATA_START or total > actual):
        f.close()
        raise CaspianError("not a supported CaspianFS v1 image or invalid superblock")
    f.seek(DIR_START * SECTOR)
    directory = f.read(DIR_SECTORS * SECTOR)
    if len(directory) != DIR_SECTORS * SECTOR:
        f.close()
        raise CaspianError("directory is truncated")
    entries = []
    occupied = []
    names = set()
    for i in range(MAX_FILES):
        raw_entry = directory[i*64:(i+1)*64]
        name_raw, file_size, start, sectors, used, _pad = ENTRY.unpack(raw_entry)
        if not used:
            continue
        name = name_raw.split(b"\0", 1)[0]
        try:
            decoded = name.decode("ascii")
        except UnicodeDecodeError:
            f.close()
            raise CaspianError(f"directory entry {i} has a non-ASCII filename")
        expected = (file_size + SECTOR - 1) // SECTOR
        if (not valid_name(decoded) or file_size > MAX_FILE or sectors != expected):
            f.close()
            raise CaspianError(f"directory entry {i} has invalid name/size/sector metadata")
        if file_size == 0:
            if start != 0 or sectors != 0:
                f.close()
                raise CaspianError(f"empty file '{decoded}' has an invalid extent")
        else:
            end = start + sectors
            if start < DATA_START or end > total or end < start:
                f.close()
                raise CaspianError(f"file '{decoded}' has an out-of-range extent")
            for a, b, other in occupied:
                if start < b and a < end:
                    f.close()
                    raise CaspianError(f"file '{decoded}' overlaps the extent of '{other}'")
            occupied.append((start, end, decoded))
        if decoded in names:
            f.close()
            raise CaspianError(f"duplicate filename: {decoded}")
        names.add(decoded)
        entries.append({"slot": i, "name": decoded, "size": file_size,
                        "start": start, "sectors": sectors})
    return f, p, total, entries

def backup(path):
    p = Path(path)
    candidate = p.with_name(p.name + ".bak")
    n = 1
    while candidate.exists():
        candidate = p.with_name(p.name + f".bak.{n}")
        n += 1
    shutil.copy2(p, candidate)
    return candidate

def atomic_write_image(path, image_file, total, entries, changed_data=None):
    """Write directory and any new payloads to a temp image, then atomically replace."""
    p = Path(path)
    tmp_fd, tmp_name = tempfile.mkstemp(prefix=p.name + ".", suffix=".tmp", dir=str(p.parent))
    os.close(tmp_fd)
    try:
        shutil.copyfile(p, tmp_name)
        with open(tmp_name, "r+b") as out:
            # Write any changed payload extents first.
            if changed_data:
                for start, payload in changed_data:
                    out.seek(start * SECTOR)
                    out.write(payload)
            directory = bytearray(DIR_SECTORS * SECTOR)
            for e in entries:
                raw_name = e["name"].encode("ascii")
                packed = ENTRY.pack(raw_name.ljust(32, b"\0"), e["size"],
                                    e["start"], e["sectors"], 1, bytes(16))
                off = e["slot"] * 64
                directory[off:off+64] = packed
            out.seek(DIR_START * SECTOR)
            out.write(directory)
            out.flush()
            os.fsync(out.fileno())
        os.replace(tmp_name, p)
    except Exception:
        try: os.unlink(tmp_name)
        except OSError: pass
        raise

def payload_for(f, entry):
    if entry["size"] == 0:
        return b""
    f.seek(entry["start"] * SECTOR)
    data = f.read(entry["sectors"] * SECTOR)
    if len(data) != entry["sectors"] * SECTOR:
        raise CaspianError(f"file data truncated: {entry['name']}")
    return data[:entry["size"]]

def cmd_info(args):
    f, p, total, entries = read_image(args.image)
    f.close()
    used = sum(e["sectors"] for e in entries)
    free = total - DATA_START - used
    print(f"Image:         {p}")
    print("Filesystem:    CaspianFS v1")
    print(f"Disk sectors:  {total} ({total * SECTOR // 1024} KiB)")
    print(f"Files:         {len(entries)}/{MAX_FILES}")
    print(f"Data sectors:  {total - DATA_START}")
    print(f"Used sectors:  {used}")
    print(f"Free sectors:  {free}")

def cmd_ls(args):
    f, p, total, entries = read_image(args.image)
    f.close()
    if not entries:
        print("(empty)")
    for e in entries:
        print(f'{e["name"]:<31} {e["size"]:>8} bytes')

def cmd_extract(args):
    f, p, total, entries = read_image(args.image)
    try:
        matches = [e for e in entries if e["name"] == args.name]
        if not matches:
            raise CaspianError(f"file not found: {args.name}")
        target = Path(args.output)
        if target.exists() and not args.force:
            raise CaspianError(f"output exists (use --force): {target}")
        data = payload_for(f, matches[0])
    finally:
        f.close()
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    print(f"Extracted {args.name} -> {target} ({len(data)} bytes)")

def cmd_put(args):
    f, p, total, entries = read_image(args.image)
    try:
        src = Path(args.source)
        if not src.is_file():
            raise CaspianError(f"source file not found: {src}")
        name = args.name or src.name
        try: raw_name = name.encode("ascii")
        except UnicodeEncodeError: raise CaspianError("CaspianFS filenames must be ASCII")
        if not valid_name(name):
            raise CaspianError("filename must be a valid CaspianFS path (1-31 printable ASCII chars, '/' separators allowed)")
        data = src.read_bytes()
        if len(data) > MAX_FILE:
            raise CaspianError("file exceeds CaspianFS 1 MiB per-file limit")
        old = next((e for e in entries if e["name"] == name), None)
        free_slots = [i for i in range(MAX_FILES) if all(e["slot"] != i for e in entries)]
        if old is None and not free_slots:
            raise CaspianError("directory is full (128 files max)")
        # Copy-on-write allocation: keep the old extent reserved until the new data is placed.
        occupied = []
        for e in entries:
            if e is not old and e["sectors"]:
                occupied.append((e["start"], e["start"] + e["sectors"]))
        need = (len(data) + SECTOR - 1) // SECTOR
        start = 0
        if need:
            run = 0
            for s in range(DATA_START, total):
                busy = any(a <= s < b for a, b in occupied)
                run = 0 if busy else run + 1
                if run == need:
                    start = s - need + 1
                    break
            if not start:
                raise CaspianError("not enough contiguous space (old file extent is preserved)")
        slot = old["slot"] if old else free_slots[0]
        if old:
            entries.remove(old)
        entries.append({"slot": slot, "name": name, "size": len(data),
                        "start": start, "sectors": need})
        padded = data.ljust(need * SECTOR, b"\0") if need else b""
    finally:
        f.close()
    bak = backup(p)
    atomic_write_image(p, None, total, entries, [(start, padded)] if need else None)
    print(f"Stored {name} ({len(data)} bytes). Backup: {bak}")

def cmd_delete(args):
    f, p, total, entries = read_image(args.image)
    f.close()
    found = next((e for e in entries if e["name"] == args.name), None)
    if not found:
        raise CaspianError(f"file not found: {args.name}")
    entries.remove(found)
    bak = backup(p)
    atomic_write_image(p, None, total, entries)
    print(f"Deleted {args.name}. Backup: {bak}")

def cmd_rename(args):
    f, p, total, entries = read_image(args.image)
    f.close()
    old = next((e for e in entries if e["name"] == args.old), None)
    if not old:
        raise CaspianError(f"file not found: {args.old}")
    try: raw = args.new.encode("ascii")
    except UnicodeEncodeError: raise CaspianError("CaspianFS filenames must be ASCII")
    if not valid_name(args.new):
        raise CaspianError("new name must be a valid CaspianFS path (1-31 printable ASCII chars, '/' separators allowed)")
    if any(e["name"] == args.new for e in entries):
        raise CaspianError(f"destination already exists: {args.new}")
    old["name"] = args.new
    bak = backup(p)
    atomic_write_image(p, None, total, entries)
    print(f"Renamed {args.old} -> {args.new}. Backup: {bak}")

def main():
    ap = argparse.ArgumentParser(description="Read and manage CaspianFS v1 raw disk images")
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name, fn in (("info", cmd_info), ("ls", cmd_ls)):
        p = sub.add_parser(name); p.add_argument("image"); p.set_defaults(func=fn)
    p = sub.add_parser("extract"); p.add_argument("image"); p.add_argument("name"); p.add_argument("output"); p.add_argument("--force", action="store_true"); p.set_defaults(func=cmd_extract)
    p = sub.add_parser("put"); p.add_argument("image"); p.add_argument("source"); p.add_argument("name", nargs="?"); p.set_defaults(func=cmd_put)
    p = sub.add_parser("delete"); p.add_argument("image"); p.add_argument("name"); p.set_defaults(func=cmd_delete)
    p = sub.add_parser("rename"); p.add_argument("image"); p.add_argument("old"); p.add_argument("new"); p.set_defaults(func=cmd_rename)
    args = ap.parse_args()
    try: args.func(args)
    except (CaspianError, OSError) as exc:
        print(f"caspfs: error: {exc}", file=sys.stderr)
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
