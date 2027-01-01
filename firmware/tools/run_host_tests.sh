#!/usr/bin/env bash
# Host-side protocol tests: each test/test_*.cpp compiles against lib/protocol/*.cpp.
set -euo pipefail
shopt -s nullglob
here="$(cd "$(dirname "$0")/.." && pwd)"
out="${HOST_TEST_OUT:-$here/tools/out}"; mkdir -p "$out"
srcs=("$here"/lib/protocol/*.cpp)
tests=("$here"/test/test_*.cpp)
if [ ${#srcs[@]} -eq 0 ] || [ ${#tests[@]} -eq 0 ]; then echo "no decoders/tests yet"; exit 0; fi
fail=0
for t in "${tests[@]}"; do
  name=$(basename "$t" .cpp)
  echo "--- $name"
  g++ -std=c++17 -O1 -g -Wall -Wextra -I"$here/src" -I"$here/include" -I"$here/test" \
      "${srcs[@]}" "$t" -o "$out/$name" || { fail=1; continue; }
  "$out/$name" || fail=1
done
exit $fail
