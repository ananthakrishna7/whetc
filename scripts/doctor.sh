#!/bin/sh
# Report tool versions. Exit non-zero when a required tool is missing.
# Required: cc, make, python3 >= 3.12. With FULL=1 the development tools
# (opam, frama-c, alt-ergo, z3, doxygen, hugo) are required too.
missing_req=0
missing_dev=0

ver() { # first dotted version number in the output of "$@"
    "$@" 2>&1 | head -n 3 | grep -Eo '[0-9]+(\.[0-9]+)+' | head -n 1
}

report() { # name status detail
    printf '%-10s %-8s %s\n' "$1" "$2" "$3"
}

check() { # name kind(req|dev) version-args...
    name=$1; kind=$2; shift 2
    if command -v "$name" >/dev/null 2>&1; then
        v=$(ver "$name" "$@")
        report "$name" ok "${v:-unknown version}"
    else
        report "$name" MISSING "($kind)"
        if [ "$kind" = req ]; then missing_req=1; else missing_dev=1; fi
    fi
}

check cc req --version
check make req --version

if command -v python3 >/dev/null 2>&1; then
    pv=$(python3 -c 'import sys; print("%d.%d.%d" % sys.version_info[:3])')
    if python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 12) else 1)'; then
        report python3 ok "$pv"
    else
        report python3 MISSING "$pv is too old, need >= 3.12 (req); try: brew install python"
        missing_req=1
    fi
else
    report python3 MISSING "(req, need >= 3.12)"
    missing_req=1
fi

check opam dev --version
check frama-c dev -version
check alt-ergo dev --version
check z3 dev --version
check doxygen dev --version
check hugo dev version

if [ $missing_req -ne 0 ]; then
    echo "doctor: required tools missing"
    exit 1
fi
if [ $missing_dev -ne 0 ]; then
    if [ "$FULL" = 1 ]; then
        echo "doctor: development tools missing (FULL=1); run scripts/setup-dev.sh"
        exit 1
    fi
    echo "doctor: build/test tools ok; development tools missing (run scripts/setup-dev.sh, check with make doctor FULL=1)"
    exit 0
fi
echo "doctor: all tools present"
