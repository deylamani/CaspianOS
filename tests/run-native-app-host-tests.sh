#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
tmp="${TMPDIR:-/tmp}/caspian-native-app-test-$$"
trap 'rm -f "$tmp"' EXIT HUP INT TERM
"$CC" -std=c11 -Wall -Wextra -Werror -I. -Ikernel/include \
    tests/native_app_host_test.c -o "$tmp"
"$tmp"
