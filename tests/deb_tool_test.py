import gzip
import io
import subprocess
import sys
import tarfile
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "deb.py"
AR_MAGIC = b"!<arch>\n"


def ar_member(name, data):
    name_field = (name + "/").encode("ascii").ljust(16)
    header = (
        name_field
        + b"0".ljust(12)
        + b"0".ljust(6)
        + b"0".ljust(6)
        + b"100644".ljust(8)
        + str(len(data)).encode("ascii").ljust(10)
        + b"`\n"
    )
    assert len(header) == 60
    return header + data + (b"\n" if len(data) & 1 else b"")


def control_tar(control, symlink=False):
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w") as archive:
        entry = tarfile.TarInfo("./control")
        if symlink:
            entry.type = tarfile.SYMTYPE
            entry.linkname = "elsewhere"
            entry.size = 0
            archive.addfile(entry)
        else:
            encoded = control.encode("utf-8")
            entry.size = len(encoded)
            archive.addfile(entry, io.BytesIO(encoded))
    return gzip.compress(raw.getvalue())


def make_deb(path, control, architecture="amd64", depends=""):
    control_text = (
        "Package: sample-tool\n"
        "Version: 1.2.3-1\n"
        f"Architecture: {architecture}\n"
        + (f"Depends: {depends}\n" if depends else "")
        + "Description: sample package\n"
    )
    members = [
        ar_member("debian-binary", b"2.0\n"),
        ar_member(
            "control.tar.gz",
            control if isinstance(control, bytes)
            else control_tar(control_text if control is None else control),
        ),
        ar_member("data.tar.xz", b"opaque compressed payload"),
    ]
    path.write_bytes(AR_MAGIC + b"".join(members))


def run_tool(*args, succeeds=True):
    result = subprocess.run(
        [sys.executable, str(TOOL), "inspect", *map(str, args)],
        capture_output=True,
        text=True,
    )
    if succeeds and result.returncode:
        raise AssertionError(result.stderr)
    if not succeeds and result.returncode == 0:
        raise AssertionError("command unexpectedly succeeded")
    return result


class DebInspectionTest(unittest.TestCase):
    def test_reports_metadata_and_refuses_execution(self):
        with tempfile.TemporaryDirectory() as temp:
            package = Path(temp) / "sample.deb"
            make_deb(package, None, depends="libc6 (>= 2.36) | libc6.1")
            result = run_tool(package)
            self.assertIn("package: sample-tool", result.stdout)
            self.assertIn("architecture: amd64", result.stdout)
            self.assertIn("libc6 (>= 2.36) | libc6.1", result.stdout)
            self.assertIn("data archive: data.tar.xz", result.stdout)
            self.assertIn("not extracted", result.stdout)
            self.assertIn(
                "binary compatibility: Linux ELF, loader, and syscall ABI are unsupported",
                result.stdout,
            )

    def test_reports_architecture_mismatch_without_installing(self):
        with tempfile.TemporaryDirectory() as temp:
            package = Path(temp) / "arm.deb"
            make_deb(package, None, architecture="arm64")
            result = run_tool(package)
            self.assertIn("architecture does not match CaspianOS x86_64", result.stdout)
            self.assertIn("installability: rejected", result.stdout)

    def test_rejects_invalid_ar_and_control_archive(self):
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            bad_ar = temp / "bad.deb"
            bad_ar.write_bytes(b"!<arch>\nshort")
            result = run_tool(bad_ar, succeeds=False)
            self.assertIn("truncated ar member header", result.stderr)

            bad_control = temp / "link.deb"
            members = [
                ar_member("debian-binary", b"2.0\n"),
                ar_member("control.tar.gz", control_tar("", symlink=True)),
                ar_member("data.tar", b""),
            ]
            bad_control.write_bytes(AR_MAGIC + b"".join(members))
            result = run_tool(bad_control, succeeds=False)
            self.assertIn("control must be a regular file", result.stderr)

    def test_rejects_duplicate_control_fields(self):
        with tempfile.TemporaryDirectory() as temp:
            package = Path(temp) / "duplicate.deb"
            control = (
                "Package: sample\n"
                "Version: 1\n"
                "Architecture: amd64\n"
                "Package: second\n"
            )
            make_deb(package, control)
            result = run_tool(package, succeeds=False)
            self.assertIn("duplicate control field", result.stderr)


if __name__ == "__main__":
    unittest.main()
