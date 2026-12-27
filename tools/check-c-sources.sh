#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

CC="${CC:-clang}"
CXX="${CXX:-clang++}"
if ! command -v "$CC" >/dev/null 2>&1; then
    echo "ERROR: C syntax-check compiler '$CC' not found." >&2
    exit 1
fi
if find kernel -type f \( -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' \) -print -quit | grep -q . &&
   ! command -v "$CXX" >/dev/null 2>&1; then
    echo "ERROR: C++ syntax-check compiler '$CXX' not found." >&2
    exit 1
fi

count=0
while IFS= read -r f; do
    [ -n "$f" ] || continue
    "$CC" --target=x86_64-elf -std=gnu11 -Wall -Wextra \
        -Werror=implicit-function-declaration -ffreestanding \
        -fno-stack-protector -fno-stack-check -fno-PIC -m64 \
        -march=x86-64 -mno-red-zone -mcmodel=kernel \
        -Ikernel/include -fsyntax-only "$f"
    count=$((count + 1))
done < <(find kernel -type f -name '*.c' | sort)

cpp_count=0
while IFS= read -r f; do
    [ -n "$f" ] || continue
    "$CXX" --target=x86_64-elf -std=gnu++17 -Wall -Wextra \
        -Werror=implicit-function-declaration -ffreestanding \
        -fno-exceptions -fno-rtti -fno-use-cxa-atexit \
        -fno-stack-protector -fno-stack-check -fno-PIC -m64 \
        -march=x86-64 -mno-red-zone -mcmodel=kernel \
        -Ikernel/include -fsyntax-only "$f"
    cpp_count=$((cpp_count + 1))
done < <(find kernel -type f \( -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' \) | sort)

echo "Source syntax check passed: $count C and $cpp_count C++ translation units."
