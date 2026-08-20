#!/usr/bin/env bash
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TEST_OUTPUT="$(mktemp -d "${TMPDIR:-/tmp}/chain-reaction-tests.XXXXXX")"
trap 'rm -rf "$TEST_OUTPUT"' EXIT

cd "$PROJECT_ROOT"
make >/dev/null

run_success_case() {
    local name="$1"
    local expected="$2"
    shift 2
    if ! env "$@" ./master --auto >"$TEST_OUTPUT/$name.log" 2>&1; then
        printf 'FAIL %-10s unexpected non-zero exit\n' "$name"
        sed -n '1,120p' "$TEST_OUTPUT/$name.log"
        return 1
    fi
    if ! grep -Fq "Simulation ended: $expected" "$TEST_OUTPUT/$name.log"; then
        printf 'FAIL %-10s expected termination %s\n' "$name" "$expected"
        sed -n '1,120p' "$TEST_OUTPUT/$name.log"
        return 1
    fi
    printf 'PASS %-10s %s\n' "$name" "$expected"
}

run_success_case timeout timeout SIM_CONFIG=config/timeout.conf
run_success_case blackout blackout SIM_CONFIG=config/blackout.conf
run_success_case explode explode SIM_CONFIG=config/explode.conf SIM_FIXED_ATOMIC_NUMBER=20

if env SIM_CONFIG=config/meltdown.conf SIM_FORK_FAILURE_AFTER=0 \
    ./master --auto >"$TEST_OUTPUT/meltdown.log" 2>&1; then
    printf 'FAIL %-10s expected non-zero exit\n' meltdown
    exit 1
fi
if ! grep -Fq "Simulation ended: meltdown" "$TEST_OUTPUT/meltdown.log"; then
    printf 'FAIL %-10s expected termination meltdown\n' meltdown
    sed -n '1,120p' "$TEST_OUTPUT/meltdown.log"
    exit 1
fi
printf 'PASS %-10s meltdown\n' meltdown
