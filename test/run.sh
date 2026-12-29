#!/bin/bash
# Checks the fan rules on this computer:  test/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
c++ -std=c++11 -Wall -Wextra -I../lib/BoosterCommon/src fan_logic_test.cpp -o "$out/test"
"$out/test"
