#!/usr/bin/env bash
# The store and site checks as one shell test, so scripts/mutations.py can
# run them for its "script" suite. Prints one "FAIL: " line per problem.
set -uo pipefail
cd "$(dirname "$0")/.."
status=0
node site/validate.mjs 2>&1 | sed -n 's/^- /FAIL: validate.mjs: /p'
[ "${PIPESTATUS[0]}" -eq 0 ] || status=1
if ! python3 scripts/check-store-graphics.py >/dev/null 2>&1; then
  echo "FAIL: check-store-graphics.py"
  status=1
fi
exit $status
