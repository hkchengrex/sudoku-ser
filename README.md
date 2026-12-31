# Sudoku Explainer Ratings in C

Rate classic 9×9 puzzles with Sudoku Explainer 1.2.1.3 rules in
[Python](#python), on the [command line](#command-line) or in [C](#c-library).

**205× faster than Java `serate`** on 2,061 puzzles with identical ratings.
On Windows x64, C took 1.002 seconds and Java took 205.10 seconds.

## Python

Install from [PyPI](https://pypi.org/project/sudoku-ser/) with Python 3.10+.

```sh
pip install sudoku-ser
```

```python
import serate

puzzle = "000010006000050790800603004080000031003008007000400000514000000000000503600001000"
print(serate.score(puzzle))         # Rating(rating=9.7, pearl=1.2, diamond=1.2)
print(serate.rate_many([puzzle]))   # [9.7]
steps = serate.trace(puzzle).steps
```

Pass a puzzle string or 81 numeric bytes. Invalid grids raise
`serate.InvalidPuzzle` and multiple solutions raise `serate.AmbiguousPuzzle`.
Use `assume_unique=True` with `rate_many` only for grids already proven unique.

### Build from source

Run from the repository root in a Python virtual environment.

**Linux and macOS** (GCC or Clang)

```sh
python -m pip install .
```

**Windows** (PowerShell with Zig and Ninja)

```powershell
$env:CMAKE_GENERATOR = "Ninja"
$env:CC = "zig cc -mcpu=baseline"
python -m pip install .
```

## Command line

Use 64-bit GCC or Clang with 128-bit integers and vector extensions.
Avoid `-ffast-math` because it can change ratings.

### Linux

On Debian or Ubuntu, install `build-essential` if you need a compiler.

```sh
cc -std=c11 -O3 serate.c main.c -o serate
```

### Windows

```powershell
zig cc -std=c11 -O3 serate.c main.c -o serate.exe
```

### Usage

```sh
./serate 000010006000050790800603004080000031003008007000400000514000000000000503600001000
# 9.7/1.2/1.2
```

Enter 81 cells in row order. Use `1`–`9` for clues and `.` or `0` for blanks.
For batch input, put one puzzle per line.

```sh
./serate < puzzles.txt
./serate -f '%g %r' < puzzles.txt > ratings.txt
```

The default output is `%r/%p/%d`.

| Field | Rating |
| --- | --- |
| `%r` SER | Hardest step in the solve |
| `%p` Pearl | Hardest step up to and including the first placement |
| `%d` Diamond | First step |

`%g` copies the input line. Run `./serate --man` for all fields and filters.

A rating of `20.0` means the rules ran out, a filter rejected the puzzle,
or the grid has multiple solutions. Completed and contradictory grids
score `0.0`. Contradictions also produce a diagnostic and a nonzero exit status.

## C library

Compile `serate.c`, link the CMake target `serate_lib` or build a shared library.

**Linux**

```sh
cc -std=c11 -O3 -fPIC -shared serate.c -o libserate.so
```

**Windows**

```powershell
zig cc -std=c11 -O3 -DSERATE_BUILD -shared serate.c -o serate.dll
```

Pass 81 numeric bytes with zero for blanks. Scores are integer tenths (`97` means 9.7).
Negative results indicate errors.

```c
#include "serate.h"

int rate_puzzle(const uint8_t puzzle[81]) {
    SerRating scores;
    return ser_score(puzzle, SER_FULL, &scores);
}
```

See [serate.h](https://github.com/hkchengrex/sudoku-ser/blob/main/serate.h)
for batch scoring, filters, traces and error codes.

[Build and test with CMake](https://github.com/hkchengrex/sudoku-ser/blob/main/tests/README.md#release-checks)

## Attribution

We reimplemented the rating rules of Nicolas Juillerat’s
[Sudoku Explainer](https://github.com/1to9only/SudokuExplainer) and Glenn
Fowler’s `serate` in C, using [commit `729c00e`](https://github.com/1to9only/SudokuExplainer/commit/729c00e3dc4514d40f5fbaec616e1e8dfea286e7)
as the reference.

[MIT license](https://github.com/hkchengrex/sudoku-ser/blob/main/LICENSE)
