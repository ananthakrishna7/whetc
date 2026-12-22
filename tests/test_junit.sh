#!/bin/sh
# Checks the JUnit XML produced by `make test`, and that a failing test is
# reported as a failure (non-zero exit plus <failure> in its XML).
# utest.h does not emit <failure> itself; scripts/junit-normalize.py (run by
# the Makefile after each binary) rewrites failed testcases to carry one.
# Run from the repo root: sh tests/test_junit.sh
set -eu

CC=${CC:-cc}
RESULTS=build/test-results
FAILS=0
# Same invocation the Makefile uses.
NORMALIZE=$(sed -n 's/^JUNIT_NORMALIZE := //p' Makefile)

fail() { echo "FAIL: $*" >&2; FAILS=$((FAILS + 1)); }
parses() { python3 -c "import xml.dom.minidom,sys; xml.dom.minidom.parse(sys.argv[1])" "$1"; }

make test >/dev/null || { echo "FAIL: make test did not pass" >&2; exit 1; }

# <binary> <expected number of <testcase> elements>
EXPECTED="test_conf 8
test_heat 17
test_judge 20
test_lang 18
test_problem 19
test_reviewlog 10
test_sm2 9
test_store 11"

echo "$EXPECTED" | while read -r name want; do
    xml="$RESULTS/$name.xml"
    if [ ! -f "$xml" ]; then echo "FAIL: missing $xml" >&2; exit 1; fi
    parses "$xml" || { echo "FAIL: $xml does not parse" >&2; exit 1; }
    got=$(grep -o '<testcase' "$xml" | wc -l | tr -d ' ')
    if [ "$got" != "$want" ]; then
        echo "FAIL: $xml has $got <testcase>, expected $want" >&2; exit 1
    fi
    if grep -q '<failure' "$xml"; then
        echo "FAIL: $xml contains a failure" >&2; exit 1
    fi
    grep -q 'failures="0"' "$xml" || { echo "FAIL: $xml lacks failures=\"0\"" >&2; exit 1; }
    echo "ok: $xml ($got testcases)"
done || FAILS=$((FAILS + 1))

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Failing fixture: built here, never by `make test`.
$CC -std=c11 -Wall -Wextra -Werror -iquote third_party -o "$tmp/failing_test" tests/fixtures/failing_test.c
if "$tmp/failing_test" --output="$tmp/failing.xml" >/dev/null 2>&1; then
    fail "failing fixture exited 0"
fi
$NORMALIZE "$tmp/failing.xml" || fail "normaliser rejected failing fixture XML"
grep -q '<failure message=' "$tmp/failing.xml" || fail "failing fixture XML has no <failure>"
grep -q 'failures="1"' "$tmp/failing.xml" || fail "failing fixture XML has wrong failures count"
parses "$tmp/failing.xml" || fail "failing fixture XML does not parse"

# Normaliser: awkward body (<, &, quotes), idempotence, passing file untouched.
cat > "$tmp/odd.xml" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<testsuites tests="2" name="All">
<testsuite name="Tests" tests="2">
<testcase name="s.ok"></testcase>
<testcase name="s.odd">f.c:1: Failure
  Expected : "a<b" && 'c' & d
    Actual : "x"
</testcase>
</testsuite>
</testsuites>
XML
$NORMALIZE "$tmp/odd.xml" || fail "normaliser rejected odd.xml"
parses "$tmp/odd.xml" || fail "odd.xml does not parse after normalising"
grep -q '&lt;' "$tmp/odd.xml" && grep -q '&amp;' "$tmp/odd.xml" || fail "odd.xml body not escaped"
grep -q 'failures="1"' "$tmp/odd.xml" || fail "odd.xml failures count wrong"
cp "$tmp/odd.xml" "$tmp/odd2.xml"
$NORMALIZE "$tmp/odd2.xml"
cmp -s "$tmp/odd.xml" "$tmp/odd2.xml" || fail "normaliser is not idempotent"
cp "$RESULTS/test_sm2.xml" "$tmp/pass.xml"
$NORMALIZE "$tmp/pass.xml"
cmp -s "$RESULTS/test_sm2.xml" "$tmp/pass.xml" || fail "normaliser changed a passing file"
echo "<broken" > "$tmp/bad.xml"
rc=0
$NORMALIZE "$tmp/bad.xml" 2>/dev/null || rc=$?
[ "$rc" = 2 ] || fail "normaliser should exit 2 on unparseable input (got $rc)"

if [ "$FAILS" -ne 0 ]; then echo "test_junit: FAILED" >&2; exit 1; fi
echo "test_junit: ok"
