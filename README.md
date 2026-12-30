# sudoku-ser — 205× faster than Java serate on 2,061 puzzles

Compute Sudoku Explainer Ratings (SER) for classic 9×9 puzzles using the
1.2.1.3 rules. Use the [command line](#rating-puzzles), [Python](#python)
or the [C library](#c-library).

On Windows x64, the C command rated 2,061 puzzles in **1.002 seconds**
versus **205.10 seconds** for Java. All SER, pearl and diamond scores matched.
Times are medians of three fresh runs per command, including startup and
piped input and output. Java used one active processor and serial GC.

## Build and run

Use 64-bit GCC or Clang with C11, 128-bit integers and vector extensions.
Avoid fast math because the scorer compares unrounded difficulties.

```sh
cc -std=c11 -O3 serate.c main.c -o serate
./serate 000010006000050790800603004080000031003008007000400000514000000000000503600001000
# 9.7/1.2/1.2
```

On Windows, run `.\serate.exe --man` from the x64 bundle or build with Zig.
Define `SERATE_BUILD` only for the DLL.

```powershell
zig cc -std=c11 -O3 serate.c main.c -o serate.exe
zig cc -std=c11 -O3 -DSERATE_BUILD -shared serate.c -o serate.dll
```

CMake builds the command, library and [tests](https://github.com/hkchengrex/sudoku-ser/blob/main/tests/README.md#release-checks).
Add `-DBUILD_SHARED_LIBS=ON` for a shared library.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Python

Install `sudoku-ser` on Python 3.10+ from a platform wheel with
`python -m pip install path/to/package.whl` or from source with
`python -m pip install .`. On Windows, a source build with Zig and Ninja
uses these PowerShell settings.

```powershell
$env:CMAKE_GENERATOR = "Ninja"
$env:CC = "zig cc -mcpu=baseline"
python -m pip install .
```

```python
import serate

puzzle = "000010006000050790800603004080000031003008007000400000514000000000000503600001000"
print(serate.score(puzzle))         # Rating(rating=9.7, pearl=1.2, diamond=1.2)
print(serate.rate_many([puzzle]))   # [9.7]
print(serate.trace(puzzle).rating)  # 9.7
```

Pass 81 ASCII digits or dots as a string, or 81 numeric bytes in 0–9.
Zero and dot mark blanks. A solved grid scores zero. Invalid or impossible
grids raise `InvalidPuzzle`. Multiple solutions raise `AmbiguousPuzzle`.
Both exceptions subclass `ValueError`.

- `score(board, mode="full")` returns SER, pearl and diamond as decimals.
  The optional `"pearl"` and `"diamond"` filters can stop early with a
  rating of 20.0. Pearl stays zero if the first placement was never reached.
- `rate_many(boards)` scores a batch in one C call and preserves input order.
  Errors identify the zero-based board index. Split large inputs into
  batches to limit memory. Use `assume_unique=True` only for proven unique grids.
- `trace(board)` returns the full rating and ordered steps with ratings,
  placements, chain lengths, sort keys and eliminations. Candidate IDs
  follow the [C API](#c-library).

## Rating puzzles

Pass a puzzle as an argument or provide one per line. The first 81 characters
give the cells in row order. Use 1–9 for clues and `.` or `0` for blanks.
The CLI treats other characters as blanks and skips short lines.

```sh
./serate --input=puzzles.txt --output=ratings.txt --format='%n %g %r/%p/%d'
./serate -f '%r' < puzzles.txt
```

The default output is `%r/%p/%d`. For example, `9.7/1.2/1.2` means that
the first step placed a digit at difficulty 1.2 and a later step reached 9.7.

| Field | Meaning |
| --- | --- |
| `%r` | SER, the highest difficulty in the solve |
| `%p` | Pearl, the highest difficulty through the first placement |
| `%d` | Diamond, the difficulty of the first deduction |
| `%g` | Original input line including any suffix |
| `%n` | Puzzle number starting at 1 |
| `%e` | Elapsed time |
| `%%` | Literal percent sign |

Use `--pearl` to stop when a later step exceeds the pearl. `--diamond`
also stops when the pearl would exceed the diamond. Run `serate --man`
for all options.

A filter rejection or exhausted rules yield a rating of 20.0. Ambiguous
grids return `20.0/0.0/0.0`. Completed and contradictory grids both return
`0.0/0.0/0.0`. A contradiction also produces a diagnostic and a nonzero
exit status. Processing continues with the next grid.

## C library

Include [serate.h](https://github.com/hkchengrex/sudoku-ser/blob/main/serate.h) and compile
`serate.c` or link the CMake target `serate_lib`. Pass 81 numeric bytes
per grid, with 0 for a blank. Scores are **integer tenths** (97 means 9.7).

```c
#include "serate.h"

int rate_puzzle(const uint8_t puzzle[81]) {
    SerRating scores;
    return ser_score(puzzle, SER_FULL, &scores);
}
```

- `ser_score` checks uniqueness and fills `rating`, `pearl` and `diamond`.
  Select `SER_FULL`, `SER_PEARL` or `SER_DIAMOND`.
- `ser_rate` takes contiguous boards and writes one rating or error per board.
  Use `ser_rate_unique` only when every puzzle is already proven unique.
- `ser_trace` writes the ordered deductions to an array of `SER_TRACE_CAPACITY`
  integers. Each record contains rating, placement, chain length, sort key,
  elimination count and elimination IDs. A zero rating ends the stream.
  A zero placement means elimination only. For any nonzero ID,
  `(id - 1) / 9` gives the zero-based cell and `(id - 1) % 9 + 1` the digit.

Negative results are error codes. All entry points are thread-safe.

## Scoring

The scorer follows the reference technique order through all five advanced
chain stages. It processes simultaneous eliminations in cell and digit
order for reproducible results. Java’s traversal order can differ, which
can change proof lengths and break ties differently. See the
[validation summary](https://github.com/hkchengrex/sudoku-ser/blob/main/tests/README.md#historical-validation).

## Attribution

We reimplemented the rating rules of Nicolas Juillerat’s
[Sudoku Explainer](https://github.com/1to9only/SudokuExplainer) and Glenn
Fowler’s `serate` in C. We compared scores and deductions against the Java
implementation at [commit `729c00e`](https://github.com/1to9only/SudokuExplainer/commit/729c00e3dc4514d40f5fbaec616e1e8dfea286e7).

[MIT license](https://github.com/hkchengrex/sudoku-ser/blob/main/LICENSE)
