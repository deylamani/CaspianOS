#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
tmp="${TMPDIR:-/tmp}/caspian-cpk-test-$$"
trap 'rm -f "$tmp"' EXIT HUP INT TERM
"$CC" -std=c11 -Wall -Wextra -Werror -I. -Ikernel/include tests/cpk_host_test.c -o "$tmp"
"$tmp"
