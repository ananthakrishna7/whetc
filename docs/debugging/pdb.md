# Debugging a Python solution with pdb

Worked example: `tests/fixtures/solutions/pyerr.py`, which raises `IndexError`
because `third_word()` is given the two-word line `hello world`
(Python 3.9.6; newer versions print slightly different banners).

## See the failure first

The debug re-run (or `python3 -X dev -X faulthandler tests/fixtures/solutions/pyerr.py < tests/fixtures/judge/echo-two/tests/01.in`) prints
the traceback on stderr:

    IndexError: list index out of range

## Start the debugger

pdb reads its commands from stdin, so a solution that also reads stdin cannot
share it. While debugging, read the test input from a file instead, e.g.
change `sys.stdin` to `open("01.in")` in the `for` loop. Then either run under pdb:

    python3 -m pdb sol.py

or put `breakpoint()` where you want to stop and run `python3 sol.py`
(`breakpoint()` calls pdb in Python 3.7+). An uncaught exception under
`python3 -m pdb` drops into post-mortem mode at the failing line.

### `breakpoint()` variant

Edit the solution (reading from a file, as above) and stop just before the call:

    for line in open("01.in"):
        breakpoint()
        print(third_word(line))

`python3 sol.py` then stops at that line with a `(Pdb)` prompt (not run here
beyond the `python3 -m pdb` session below; the commands are expected to be identical):
`p line`, `step` into `third_word`, `where`, `continue`.

## Commands

| Command | Does |
|---|---|
| `break N` / `break FILE:N` | breakpoint at a line (`tbreak` for one-shot) |
| `continue` (`c`) | run to the next breakpoint |
| `next` (`n`) / `step` (`s`) | one line, over / into calls |
| `p EXPR` | print an expression |
| `where` (`w`), `up`, `down` | backtrace and frame selection |
| `list` (`l`) | show source around the current line |
| `quit` (`q`) | leave |

## Session (abridged)

`sol.py` is `pyerr.py` with `sys.stdin` replaced by `open("01.in")`
(`01.in` is a copy of `tests/fixtures/judge/echo-two/tests/01.in`: `hello world` / `second line`):

    $ python3 -m pdb sol.py
    > /private/tmp/dbg/sol.py(1)<module>()
    -> import sys
    (Pdb) break 5
    Breakpoint 1 at /private/tmp/dbg/sol.py:5
    (Pdb) continue
    > /private/tmp/dbg/sol.py(5)third_word()
    -> return line.split()[2]
    (Pdb) p line
    'hello world\n'
    (Pdb) p line.split()
    ['hello', 'world']
    (Pdb) up
    > /private/tmp/dbg/sol.py(9)<module>()
    -> print(third_word(line))
    (Pdb) list
      4  	def third_word(line):
      5 B	    return line.split()[2]
      ...
      8  	for line in open("01.in"):
      9  ->	    print(third_word(line))
    [EOF]

The list has two elements, so index 2 does not exist: the third word is
`split()[2]` only for inputs with three or more words.
