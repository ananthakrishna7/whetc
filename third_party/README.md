# Vendored libraries

Copied into the repo, not submodules: nothing updates itself. Bump by hand,
update this file (version, URL, SHA-256) in the same commit.
`make SYSTEM_SQLITE=1` links the system SQLite instead of the vendored copy.
Vendored code is compiled with relaxed flags (no `-Werror`), except `utest.h`,
which is only included by tests and compiles clean under the project flags.

Licences: SQLite public domain, tomlc17 MIT (`LICENSE.tomlc17`), utest.h Unlicense (public domain, text inside the header).

## SQLite 3.55.0 (public domain)

Amalgamation `sqlite-amalgamation-3550000.zip`
URL: https://sqlite.org/2026/sqlite-amalgamation-3550000.zip
(zip SHA-256 c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782)

| File | SHA-256 |
|---|---|
| sqlite3.c | d16663a4682aed21b2e595c68d94758b94c1efba655636093cf18f12b4c1df5a |
| sqlite3.h | 40f64c4288bb9ec835d5f8926bfcbb610e715af625d4041a4d82beaaa3945ed6 |

SQLite is in the public domain; no licence file is required.

## tomlc17 R261116 (MIT)

Upstream: https://github.com/cktan/tomlc17, tag `R261116` (commit bfc5b9cd953daa07d095dc7e893954b2115ee8e0).

| File | URL | SHA-256 |
|---|---|---|
| tomlc17.c | https://raw.githubusercontent.com/cktan/tomlc17/R261116/src/tomlc17.c | 41cedef3c1214a5bbfac750bd2017ac7ba2952429b436af50f2582decf6e29cf |
| tomlc17.h | https://raw.githubusercontent.com/cktan/tomlc17/R261116/src/tomlc17.h | 29c0909092f4b23c7edce705167064f4a90548db5334b4aa2cd95d7ad801adb9 |
| LICENSE.tomlc17 | https://raw.githubusercontent.com/cktan/tomlc17/R261116/LICENSE | f949d0976f85076c96fc5122f0632b5a1b806d8b2badbe968c42c97230e6e79e |

Verify: `shasum -a 256 third_party/*`

## utest.h pre-ai (Unlicense)

Single-header C/C++ unit test framework, used by every `tests/test_*.c`
(`UTEST`, `EXPECT_*`/`ASSERT_*`, `UTEST_MAIN`; `--filter`, `--list-tests`,
`--output=<file>` for JUnit-style XML).
Upstream: https://github.com/sheredom/utest.h, tag `pre-ai` (commit 07447179856c4662d443c6690e3b408b20042e99),
the only tagged release (published 2026-06-04); newer work exists on the default branch but is untagged.

| File | URL | SHA-256 |
|---|---|---|
| utest.h | https://raw.githubusercontent.com/sheredom/utest.h/pre-ai/utest.h | ce6df906983501d46efb780496263098a0c011f43dfef83739602ca532d2533a |

The Unlicense text is the header comment at the top of `utest.h` itself.
Its XML output has no `<failure>` elements (a failed `<testcase>` just carries
the message as its body), so `scripts/junit-normalize.py` rewrites each XML after
the run; `make test` does this automatically.
