# sudoku-ser

Compute Sudoku Explainer Ratings (SER) for classic 9×9 puzzles using the
1.2.1.3 rules. The [`serate` command](#rating-puzzles), [Python bindings](#python)
and [C library](#c-library) share one native scorer. No Java or external solver
is required.

## Build and run

Use a 64-bit GCC or Clang-compatible compiler with C11, 128-bit integers
and vector extensions. The command and library build without Python.

```sh
cc -std=c11 -O3 serate.c main.c -o serate
./serate 000010006000050790800603004080000031003008007000400000514000000000000503600001000
# 9.7/1.2/1.2
```

On Windows, run `.\serate.exe --man` from the x64 bundle. The executable
works on its own. The bundle also includes `serate.dll` and `serate.lib`.
To build both with Zig, define `SERATE_BUILD` only for the DLL.

```powershell
zig cc -std=c11 -O3 serate.c main.c -o serate.exe
zig cc -std=c11 -O3 -DSERATE_BUILD -shared serate.c -o serate.dll
```

CMake builds the command, library and [tests](tests/README.md#release-checks).
Add `-DBUILD_SHARED_LIBS=ON` for a shared library. Avoid fast math because
the scorer compares unrounded difficulties.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Python

The `sudoku-ser` package provides the `serate` module for Python 3.10 or
newer. Install a wheel for your platform with
`python -m pip install path/to/package.whl`, using the actual wheel path.
The wheel bundles the native library and needs no compiler or NumPy.

To build from source, run `python -m pip install .` in this directory.
On Windows with Ninja and Zig on PATH, use PowerShell.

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

Supply a puzzle as an argument or put one puzzle on each input line.
The first 81 characters are the cells in row order. Use ASCII digits 1–9
for clues and `.` or `0` for blanks. Other non-digit characters also count
as blanks. Lines shorter than 81 characters are skipped. Suffixes such as
a puzzle ID are preserved by `%g`.

```sh
./serate --input=puzzles.txt --output=ratings.txt --format='%n %g %r/%p/%d'
./serate -i - -f '%r' < puzzles.txt
```

The default output is `%r/%p/%d`. Each number is a difficulty on the
Sudoku Explainer scale, printed to one decimal place.

| Field | Meaning |
| --- | --- |
| `%r` | SER, the maximum rating of any deduction in the solve |
| `%p` | Pearl, the maximum through the first placement, including that placement |
| `%d` | Diamond, the rating of the first deduction, which may eliminate candidates |
| `%g` | Original input line |
| `%n` | Puzzle number starting at 1 |
| `%e` | Time spent rating this puzzle |
| `%%` | Literal percent sign |

For example, `9.7/1.2/1.2` means that the first step placed a digit at
difficulty 1.2. A later deduction reached 9.7.

| Option | Behavior |
| --- | --- |
| `-i`, `--input`, `--in` | Read a file or `-` for standard input. Without operands, read standard input. |
| `-o`, `--output`, `--out` | Write a file or `-` for standard output. Flush after each result. |
| `-f`, `--format` | Select the output fields. |
| `-p`, `--pearl` | Stop if a later deduction exceeds the pearl. |
| `-d`, `--diamond` | Also stop if the pearl would exceed the diamond. |
| `-m`, `--man`, `--help` | Print text help. |
| `-h`, `--html` | Print HTML help. |
| `-V`, `--version` | Print the compatible rule version, `1.2.1.3`. |

For a unique puzzle, 20.0 means a filter rejected it or the rules were
exhausted. Ambiguous grids return `20.0/0.0/0.0`. Both contradictory and completed grids return
`0.0/0.0/0.0`. Contradictions also produce a diagnostic and a nonzero
exit status. Processing continues with the next grid.

## C library

Include [serate.h](serate.h) and compile [serate.c](serate.c) or link
`serate_lib`. Each puzzle is 81 numeric bytes, with 0 for a blank.
Scores in the API are **integer tenths**. For instance, 97 represents 9.7.

```c
#include "serate.h"

int rate_puzzle(const uint8_t puzzle[81]) {
    SerRating scores;
    int result = ser_score(puzzle, SER_FULL, &scores);
    if (result < 0 || result == SER_UNSOLVED) return result;
    return scores.rating;  // scores.pearl and scores.diamond are available too
}
```

- `ser_score` checks uniqueness and reports all three ratings. Select
  `SER_FULL`, `SER_PEARL` or `SER_DIAMOND`.
- `ser_rate` checks and rates a contiguous array of boards. The caller
  supplies one output `int` per board. A failed board has its own error code.
- `ser_rate_unique` is the same batch operation for a caller that has
  **already proved every puzzle uniquely solvable**. The uniqueness rules
  assume this precondition. Use the checked entry points for external input.
- `ser_trace` returns the full rating and writes the ordered decisions to
  a caller-owned array of `SER_TRACE_CAPACITY` integers. Each record begins
  with rating, placement, chain length, sort key and elimination count,
  followed by that many eliminations. A zero rating ends the stream.
  A placement of zero denotes elimination only. For any nonzero ID,
  `(id - 1) / 9` gives the zero-based cell and `(id - 1) % 9 + 1` the digit.

Negative results distinguish bad input, ambiguity, a short trace buffer,
an inconsistent deduction and allocation failure. See [the header](serate.h)
for the constants. Entry points are thread-safe. Tables initialize once,
and search memory belongs to the call. For parallel batches, split the rows
across workers. No worker shares a mutable search graph.

## Scoring

The scorer follows the reference technique order through all five advanced
chain stages. It processes simultaneous eliminations in cell and digit
order for reproducible results. Java’s traversal order can differ, which
can change proof lengths and break ties differently. See the
[validation summary](tests/README.md#historical-validation).

## Attribution

We reimplemented the rating rules of Nicolas Juillerat’s
[Sudoku Explainer](https://github.com/1to9only/SudokuExplainer) and Glenn
Fowler’s `serate` in C. We compared scores and deductions against the Java
implementation at [commit `729c00e`](https://github.com/1to9only/SudokuExplainer/commit/729c00e3dc4514d40f5fbaec616e1e8dfea286e7).

[MIT license](LICENSE)
