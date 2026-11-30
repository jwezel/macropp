#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PYTHONPP="${PYTHONPP:-$ROOT/pythonpp/pythonpp}"
TESTS="$ROOT/pythonpp/tests"
OUT="$ROOT/builddir/pythonpp-tests"

if [[ ! -x "$PYTHONPP" ]]; then
  echo "pythonpp: driver not found at $PYTHONPP" >&2
  exit 1
fi

mkdir -p "$OUT"
failed=0

for input in "$TESTS"/*.py; do
  name="$(basename "$input" .py)"
  expected="$TESTS/$name.out"
  actual="$OUT/$name.actual"

  if [[ ! -f "$expected" ]]; then
    echo "FAIL $name: missing $expected" >&2
    failed=1
    continue
  fi

  if ! "$PYTHONPP" "$input" > "$actual"; then
    echo "FAIL $name: pythonpp exited with an error" >&2
    failed=1
    continue
  fi

  if ! diff -u "$expected" "$actual"; then
    echo "FAIL $name" >&2
    failed=1
  else
    echo "PASS $name"
  fi
done

exit "$failed"
