# Debugging a C solution with lldb (macOS; transcript from Linux)

Worked example: `tests/fixtures/solutions/overflow.c`, a heap overflow
(`a[4]` on a 4-int array).

Note on provenance: the macOS machine this was written on has Developer Mode
off (`DevToolsSecurity -status`), so lldb could not attach to a process there
("cannot get permission to debug processes"). The transcript below was captured
with lldb 19.1.7 on Linux aarch64 (`gcc:latest` Docker image); the commands are
expected to be the same on macOS (untested there). On macOS run `sudo DevToolsSecurity -enable` once first. Apple's
clang is expected to accept the same `-fsanitize=address` flags and to use the same
sanitizer symbol `__asan_report_store4`, but this is untested on macOS.

## Build and start

The flags match `debug_compile` in `languages.toml`. The transcript was recorded
with `-fsanitize=address` only (not tested with `undefined`).

    cc -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer -o overflow overflow.c -lm
    lldb ./overflow

## Commands

| Command | Does |
|---|---|
| `breakpoint set --file F --line N [--condition 'i == 4']` | stop there (`b F:N` also works) |
| `process launch -i tests/fixtures/judge/echo-two/tests/01.in` | start with stdin from a file (below, `in.txt` is a copy; this program ignores stdin) |
| `next` / `step` | one line, over / into calls |
| `continue` | run on |
| `frame variable i`, `expression -- EXPR` | print variables / evaluate |
| `memory read --format d --size 4 --count 4 \`a\`` | dump 4 ints at the pointer `a` (lldb has no `@`) |
| `thread backtrace` / `frame select N` | backtrace / select a frame |
| `quit` | leave |

## Session (abridged)

    (lldb) breakpoint set --file overflow.c --line 11 --condition 'i == 4'
    Breakpoint 1: where = overflow`main + 48 at overflow.c:11:10, address = 0x00000000004009b4
    (lldb) process launch -i in.txt
    * thread #1, name = 'overflow', stop reason = breakpoint 1.1
    -> 11  	        a[i] = i;
    (lldb) frame variable i
    (int) i = 4
    (lldb) memory read --format d --size 4 --count 4 `a`
    0xfc1ff63e0010: 0
    0xfc1ff63e0014: 1
    0xfc1ff63e0018: 2
    0xfc1ff63e001c: 3
    (lldb) breakpoint set --name __asan_report_store4
    Breakpoint 2: where = libasan.so.8`__asan_report_store4, address = 0x0000fffff79a02c0
    (lldb) continue
    * thread #1, name = 'overflow', stop reason = breakpoint 2.1
    (lldb) thread backtrace
    * thread #1, name = 'overflow', stop reason = breakpoint 2.1
      * frame #0: 0x0000fffff79a02c0 libasan.so.8`__asan_report_store4
        frame #1: 0x0000000000400a20 overflow`main at overflow.c:11:14
        ...
    (lldb) frame select 1
    frame #1: 0x0000000000400a20 overflow`main at overflow.c:11:14
    -> 11  	        a[i] = i;
    (lldb) frame variable i
    (int) i = 4

Iteration `i == 4` writes past the end of a 4-element array; the bound should be
`i < 4`. `continue` then prints the AddressSanitizer report
(`heap-buffer-overflow ... WRITE of size 4 ... overflow.c:11`).
