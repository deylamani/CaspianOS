#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

CC="${CC:-cc}"
if ! command -v "$CC" >/dev/null 2>&1; then
    echo "ERROR: C test compiler '$CC' not found." >&2
    exit 1
fi

test_bin="$(mktemp "${TMPDIR:-/tmp}/caspianos-mouse-test.XXXXXX")"
trap 'rm -f "$test_bin"' EXIT

"$CC" -std=c11 -Wall -Wextra -Werror \
    -Itests/mocks -Ikernel/include \
    kernel/arch/x86_64/mouse.c tests/mouse_driver_test.c \
    -o "$test_bin"
"$test_bin"
