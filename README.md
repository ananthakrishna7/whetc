# whetc

Practice data structures and algorithms in your terminal, in C and Python,
with spaced repetition. Work in progress (v0.1).

## Build

Needs only a C11 compiler and make; SQLite and a TOML parser are vendored in `third_party/`.

    make            # builds build/whetc
    make test       # unit tests
    make sanitize   # tests under ASan + UBSan

Python 3.12+ is needed for the Python language track and some tests
(macOS ships 3.9: `brew install python`).

## Development

    scripts/setup-dev.sh     # opam, Frama-C, Alt-Ergo, Z3, Doxygen, Hugo, Python
    make doctor FULL=1       # report tool versions, fail if any are missing

## Licence

Code: MIT (see `LICENSE`). Vendored libraries keep their own licences, see `third_party/README.md`.
