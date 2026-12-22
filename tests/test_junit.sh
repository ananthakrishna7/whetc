#!/bin/sh
# Checks the JUnit XML produced by `make test`, and that a failing test is
# reported as a failure (non-zero exit plus failure text in its XML).
# utest.h does not emit <failure> elements: a failed <testcase> carries the
# failure message as its body, a passed one is empty (<testcase ...></testcase>).
# Run from the repo root: sh tests/test_junit.sh
set -eu

CC=${CC:-cc}
RESULTS=build/test-results
FAILS=0

fail() { echo "FAIL: $*" >&2; FAILS=$((FAILS + 1)); }

make test >/dev/null || { echo "FAIL: make test did not pass" >&2; exit 1; }

# <binary> <expected number of <testcase> elements>
EXPECTED="test_conf 7
test_heat 17
test_reviewlog 10
test_sm2 9
test_store 9"

echo "$EXPECTED" | while read -r name want; do
    xml="$RESULTS/$name.xml"
    if [ ! -f "$xml" ]; then echo "FAIL: missing $xml" >&2; exit 1; fi
    python3 -c "import xml.dom.minidom,sys; xml.dom.minidom.parse(sys.argv[1])" "$xml" \
        || { echo "FAIL: $xml does not parse" >&2; exit 1; }
    got=$(grep -o '<testcase' "$xml" | wc -l | tr -d ' ')
    if [ "$got" != "$want" ]; then
        echo "FAIL: $xml has $got <testcase>, expected $want" >&2; exit 1
    fi
    if grep -q '<testcase name="[^"]*">[^<]' "$xml"; then
        echo "FAIL: $xml contains a failed testcase" >&2; exit 1
    fi
    echo "ok: $xml ($got testcases)"
done || FAILS=$((FAILS + 1))

# Failing fixture: built here, never by `make test`.
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
$CC -std=c11 -Wall -Wextra -Werror -iquote third_party -o "$tmp/failing_test" tests/fixtures/failing_test.c
if "$tmp/failing_test" --output="$tmp/failing.xml" >/dev/null 2>&1; then
    fail "failing fixture exited 0"
fi
grep -q '<testcase name="fixture.deliberate_failure">[^<]' "$tmp/failing.xml" 2>/dev/null \
    || fail "failing fixture XML has no failure text in its testcase"
python3 -c "import xml.dom.minidom,sys; xml.dom.minidom.parse(sys.argv[1])" "$tmp/failing.xml" \
    || fail "failing fixture XML does not parse"

if [ "$FAILS" -ne 0 ]; then echo "test_junit: FAILED" >&2; exit 1; fi
echo "test_junit: ok"
