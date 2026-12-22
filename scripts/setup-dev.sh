#!/usr/bin/env bash
# Install everything needed to develop whetc (idempotent).
# Supports macOS (Homebrew) and Ubuntu/Debian (apt).
set -euo pipefail

have() { command -v "$1" >/dev/null 2>&1; }

install_macos() {
    if ! have brew; then
        echo "Homebrew is required: https://brew.sh" >&2
        exit 1
    fi
    # brew install is a no-op for formulae that are already installed.
    for f in opam z3 gmp pkg-config doxygen hugo python; do
        brew list --formula "$f" >/dev/null 2>&1 || brew install "$f"
    done
}

install_ubuntu() {
    local sudo=""
    [ "$(id -u)" -eq 0 ] || sudo="sudo"
    $sudo apt-get update
    # python3 on Ubuntu 24.04+ is >= 3.12; older releases need the deadsnakes PPA.
    $sudo apt-get install -y build-essential opam z3 libgmp-dev pkg-config \
        doxygen hugo python3 python3-venv
}

case "$(uname -s)" in
    Darwin) install_macos ;;
    Linux)
        if have apt-get; then
            install_ubuntu
        else
            echo "Unsupported Linux distribution: apt-get not found" >&2
            exit 1
        fi
        ;;
    *) echo "Unsupported OS: $(uname -s)" >&2; exit 1 ;;
esac

# Frama-C and Alt-Ergo come from opam. init is skipped when ~/.opam exists.
if [ ! -d "${OPAMROOT:-$HOME/.opam}" ]; then
    opam init --no-setup -y
fi
opam install -y frama-c alt-ergo

cat <<'MSG'

Done. Make the opam tools visible in this shell:
    eval "$(opam env)"
Then verify:
    make doctor FULL=1
MSG
