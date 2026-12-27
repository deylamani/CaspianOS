# Debian Package Metadata Inspection

Use the host-side inspector for safe `.deb` metadata review:

```sh
python3 tools/deb.py inspect package.deb
```

A Debian binary package is an `ar` archive containing `debian-binary`
(`2.0\n`), one `control.tar` archive, and one `data.tar` archive. The inspector
validates standard ar headers and padding, reads the control tar without
extracting it, and reports `Package`, `Version`, `Architecture`, `Depends`,
`Pre-Depends`, and the compressed data archive size. Control archives may be
uncompressed or use gzip, xz, bzip2, or zstd when supported by the host
Python's `tarfile` module. Extended GNU/BSD ar names and malformed or oversized
control archives are rejected.

The data archive is never unpacked, imported, or executed. This is deliberately
metadata inspection only: CaspianOS has no Linux userspace, Linux ELF loader,
Linux syscall ABI, or Debian dependency resolver. An `amd64` package may match
the CPU architecture but its Linux executables and libraries still cannot run.
Other architectures are reported as mismatches; `Architecture: all` does not
make arbitrary payloads compatible. `Depends` and `Pre-Depends` are displayed
as metadata and are not satisfied or resolved. No `.deb` can be installed by
`cpk-get`, converted to an executable Caspian app, or added to CFS by this
tool.

The inspector has bounded ar/control member counts and control metadata sizes;
it rejects path traversal in control archive members and does not write any
archive contents to disk. Tests use synthetic packages and cover valid
metadata, architecture/dependency reporting, malformed archives, and invalid
control entries:

```sh
python3 tests/deb_tool_test.py
```
