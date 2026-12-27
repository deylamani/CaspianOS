# Native App ABI and SDK

CaspianOS apps are trusted native modules linked into the kernel image. They
run in ring 0 as part of the kernel; the OS does not load app executables from
CaspianFS. There is no userspace, process isolation, dynamic ELF loader, or
Linux system-call ABI. An app bundle is source for a kernel build, not an
installable executable and not a `cpk-get` package.

## ABI v1

Include `kernel/include/caspian_app.h`. Each app exports a
`caspian_app_v1_t` in the `.caspian_apps` link section using
`CASPIAN_APP_REGISTER`. The kernel validates ABI version, descriptor size,
identifier, title, and duplicate IDs/titles among registered modules before
exposing entries in the Start menu. There are 14 registered-module slots in
addition to the 18 current built-ins.

The descriptor's `open` callback receives a versioned `caspian_app_api_v1_t`.
Its window callbacks use fixed-width C ABI arguments; draw coordinates are
framebuffer coordinates, while click coordinates are relative to the window's
content area. The API provides window lifecycle operations, clipped rectangle
and text drawing, and CaspianFS read/write/delete. The `CASPIAN_APP_KEY_*` and
`CASPIAN_APP_ERR_*` constants are part of the v1 contract. App titles are
printable ASCII and at most 31 bytes.

Storage is global trusted-kernel storage, not a security boundary. CaspianFS is
a flat table that permits logical slash-separated names, with 31-byte paths
and a 1 MiB per-file limit. Apps should namespace short paths (for example,
`apps/my-app-data`) and handle missing/unmounted storage explicitly.

The SDK examples are real registered apps:

- `kernel/apps/sdk-counter/` is C, demonstrates the ABI, mouse/keyboard input,
  and persistent storage.
- `kernel/apps/sdk-greeting/` is C++, demonstrates the same C ABI from a
  second language without using a C++ runtime.
- `kernel/apps/task-list/` demonstrates editable, persistent app data.
- `kernel/apps/unit-converter/` demonstrates keyboard and pointer-driven
  controls without requiring storage; it converts length, mass, and
  temperature values with two-decimal input and output precision.
- `kernel/apps/csv-viewer/` demonstrates bounded, read-only CaspianFS reads.

Both `.c` and `.cpp` sources under `kernel/` are compiled into the kernel by
`build.sh`; C++ compilation uses `x86_64-elf-g++`. Keep C++ freestanding:
avoid exceptions, RTTI, constructors, and standard-library/runtime calls.
Rust or another compiler can interoperate only if it emits compatible
x86_64-ELF objects and matches the C layout, `extern "C"` callbacks, kernel
code model, no-red-zone rule, and unresolved-symbol constraints. Rust is not
tested or bundled as an official SDK binding.

## Source bundles

`CAPP/1` is a deterministic ZIP source bundle containing
`caspian-app.json` plus exactly the listed source/header files. It accepts C,
C++, and Rust source extensions but no prebuilt binaries. It is not a CPK
package and cannot be installed by `cpk-get`.

```sh
python3 tools/caspian-app.py validate kernel/apps/sdk-counter
python3 tools/caspian-app.py pack kernel/apps/sdk-counter /tmp/sdk-counter.capp
python3 tools/caspian-app.py inspect /tmp/sdk-counter.capp
python3 tools/caspian-app.py unpack /tmp/sdk-counter.capp /tmp/caspian-apps
```

Unpacking creates `/tmp/caspian-apps/sdk-counter/`. For a new application,
place its reviewed source directory under `kernel/apps/`; rebuilding the ISO
compiles and links it into the kernel, and the linker-section registry adds it
to Start. For non-C/C++ toolchains, build an x86_64 relocatable object against
the same ABI and pass it to the final link:

```sh
EXTRA_OBJECTS=/tmp/my-native-app.o ./build.sh
```

The object must be built for the kernel's freestanding x86_64 code model, must
export its descriptor in `.caspian_apps`, and must not require unavailable
runtime symbols. The final kernel link rejects incompatible objects. No source
bundle or native module is loaded from disk at runtime.

## Validation

```sh
python3 tests/caspian_app_tool_test.py
sh tests/run-native-app-host-tests.sh
./tools/check-c-sources.sh
./build.sh
```
