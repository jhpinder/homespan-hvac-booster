#!/bin/bash
# Checks the fan rules and the digits on this computer:  test/run.sh
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
for t in fan_logic digits tm1637; do
    c++ -std=c++11 -Wall -Wextra -Istub -I../lib/BoosterCommon/src -I../esp32-hvac-booster-thermostat/src ${t}_test.cpp -o "$out/$t"
    "$out/$t"
done
