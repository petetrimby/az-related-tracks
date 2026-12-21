#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
sdk=${AZ_SDK:-../az-mods-sdk}
test -f "$sdk/include/azmod-mod.h" || { echo 'Set AZ_SDK to the SDK checkout' >&2; exit 1; }
python3 test.py
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for test in test-batch test-settings test-bridge test-pairs; do
  "${CC:-cc}" -Wall -Wextra -Werror -Wno-deprecated-declarations \
    -fsanitize=address,undefined -I"$sdk/include" "$test.c" -lsqlite3 -o "$out/$test"
  "$out/$test"
done
