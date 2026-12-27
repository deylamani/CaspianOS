# Caspian Package format (CPK)

CPK packages are files stored on CaspianFS, usually in `cpk/`, with a `.cpk`
suffix. The kernel package manager reads local repository files only; networking
and remote repository metadata are not implemented.

## CPK/1 format

A package is an ASCII manifest, one blank line, then exactly the number of
payload bytes declared by `payload-size`. The payload is opaque data and may
contain any byte value, including NUL and newline.

```text
CPK/1
name=sample
version=1.2.0
description=Short package description
payload-size=16

Sixteen bytes...
```

The example's payload-size must match the actual payload length. Header lines
must use LF line endings, keys are case-sensitive, and the blank line terminates
the header. Required fields are `name`, `version`, and `payload-size`;
`description` is optional. Duplicate or unknown fields are rejected. Names are
1-31 ASCII letters, digits, dots, underscores, or hyphens. Versions are
1-31 printable ASCII characters and must not contain `|`; numeric dotted
versions (such as `1.2.0`) are compared component-by-component for updates.
The complete package file is limited by CaspianFS's 1 MiB file limit, and an
empty payload is not installable.

The earlier text format remains readable:

```text
package name = sample
version = 1.0
description = Legacy package
payload:
legacy payload bytes
```

Legacy text packages are parsed through the first `payload:` line. New packages
should use CPK/1 so payload boundaries and binary data are unambiguous.

## Install behavior

The repository consists of all valid `.cpk` files on the mounted CaspianFS.
`cpk-get search TERM` searches names and descriptions; `cpk-get list available`
lists repository packages. `cpk-get install NAME` installs the highest
repository version found. `cpk-get update NAME` or `cpk-get update all` installs
newer versions of installed packages, and `cpk-get remove NAME` removes package
data and its installed record.

The installed database is `var/cpk/installed`. New records contain package
name, version, and a stable FNV-1a-derived data-file key. Older one-name-per-line
records are still recognized and are migrated when updated. Package payloads
are stored as opaque files named `p/XXXXXXXX`; the key is derived from the
package name, avoiding CaspianFS's 31-character path limit. This package format
does not execute code, register desktop applications, or provide dependency
resolution. Native applications are source modules linked into the trusted
kernel, not CPK payloads; see [Native App ABI and SDK](NATIVE-APP-ABI.md).
Debian packages are not installable; the host-only metadata inspector is
documented in [Debian Package Metadata Inspection](DEB-INSPECTION.md).

Create and inspect packages on the host with the standard-library helper:

```sh
python3 tools/cpk.py create sample 1.2.0 "Short description" ./payload.bin ./sample.cpk
python3 tools/cpk.py info ./sample.cpk
```

To add a package to a disk image, first shut down QEMU, then back up the image
and run `python3 tools/caspfs.py put disk.img ./sample.cpk cpk/sample.cpk`.
The host utility makes a numbered image backup before writing. Boot CaspianOS,
then run `cpk-get list available` or open Package Center and refresh.

The package manager integration and host-side packer tests can be run with:

```sh
sh tests/run-cpk-host-tests.sh
python3 tests/cpk_tool_test.py
```
