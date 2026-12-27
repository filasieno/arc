#!/usr/bin/env bash
set -euo pipefail
bin=$1
fail=0
suite=""
while IFS= read -r line; do
  if [[ "$line" == *. ]]; then
    suite=${line%.}
    continue
  fi
  line=${line#"${line%%[![:space:]]*}"}
  name=${line%% *}
  if [[ -z "$name" ]]; then
    continue
  fi
  if ! "$bin" --gtest_filter="${suite}.${name}"; then
    fail=1
  fi
done < <("$bin" --gtest_list_tests)
exit "$fail"
