#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
tmp="${TMPDIR:-/tmp}/caspian-install-storage-test-$$"
trap 'rm -f "$tmp"' EXIT HUP INT TERM
"$CC" -std=c11 -Wall -Wextra -Werror -I. -Ikernel/include \
    tests/install_storage_host_test.c kernel/install_storage.c -o "$tmp"
"$tmp"
echo "Installer storage host tests passed."
