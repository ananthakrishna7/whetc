# Debugging a C solution with gdb (Linux)

Worked example: `tests/fixtures/solutions/overflow.c`, a heap overflow
(`a[4]` on a 4-int array). Transcript captured with gdb 16.3 and gcc in the
`gcc:latest` Docker image (aarch64); addresses differ on your machine.

## Build and start

Compile with `-g -O0` (same flags as `debug_compile` in `languages.toml`) so variables are not optimised away. Adding AddressSanitizer
makes the bad write fail at the exact line:

    gcc -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer -o overflow overflow.c -lm
    gdb ./overflow

Feed a test through stdin from inside gdb: `run < tests/fixtures/judge/echo-two/tests/01.in`.
In the transcripts below `in.txt` is a copy of that file (this program ignores stdin).
The transcript was recorded with `-fsanitize=address` only; the `undefined` flag changes nothing here.

## Commands

| Command | Does |
|---|---|
| `break FILE:LINE` / `break FUNC` | stop there (`break FILE:LINE if i == 4` is conditional) |
| `run < in.txt` | start the program with stdin from a file |
| `next` / `step` | one line, over / into calls |
| `continue` | run to the next breakpoint |
| `print EXPR` | evaluate; `print *a@4` shows 4 ints at `a` |
| `bt` / `frame N` | backtrace / select a stack frame |
| `info locals` | all locals of the frame |
| `delete N`, `quit` | remove a breakpoint, leave |

## Session (abridged)

Stop on the iteration that overflows, inspect, then break inside the sanitizer
to get a backtrace at the faulting store:

    (gdb) break overflow.c:11 if i == 4
    (gdb) run < in.txt
    Breakpoint 1, main () at overflow.c:11
    11	        a[i] = i;
    (gdb) print i
    $1 = 4
    (gdb) print *a@4
    $2 = {0, 1, 2, 3}
    (gdb) break __asan_report_store4
    (gdb) continue
    Breakpoint 2, 0x0000fffff79a02c4 in __asan_report_store4 () from /usr/local/lib64/libasan.so.8
    (gdb) bt
    #0  0x0000fffff79a02c4 in __asan_report_store4 () from /usr/local/lib64/libasan.so.8
    #1  0x0000000000400a20 in main () at overflow.c:11
    (gdb) frame 1
    #1  0x0000000000400a20 in main () at overflow.c:11
    11	        a[i] = i;
    (gdb) print i
    $3 = 4

`i == 4` writes element 4 of a 4-element array: the loop bound should be `i < 4`.
`continue` once more prints the full AddressSanitizer report
(`heap-buffer-overflow ... WRITE of size 4 ... overflow.c:11`).

Without a sanitizer the same bug may run "fine" or crash far from the cause;
that is why the debug re-run builds with `-fsanitize=address,undefined`.

Under gdb in Docker, ASan needs ptrace allowed:
`docker run --cap-add=SYS_PTRACE --security-opt seccomp=unconfined ...`.
