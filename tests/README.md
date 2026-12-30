# Testing sudoku-ser

## Release checks

Run these checks once per target from the project root. All puzzle fixtures
are included. No Java, external datasets, benchmarks or large-scale
validation runs are required.

```sh
cc -std=c11 -O3 tests/native.c -o check-serate
./check-serate
cc -std=c11 -O3 serate.c main.c -o serate
python tests/test_cli.py ./serate
```

Alternatively, [CMake and CTest](../README.md#build-and-run) run the native
tests and, when Python is available, the six CLI tests. For the Python
package, install the wheel in a clean environment and run
`python -I tests/check_binding.py` to check scoring, batches, errors and traces.

## Fixtures

| File | Comparison |
| --- | --- |
| [paths.txt](paths.txt) | 480 deductions from five complete Java solves |
| [dynamic.txt](dynamic.txt) | 177 stage 4 proposals |
| [nested.txt](nested.txt) | 186 stage 5 proposals on a grid with two added clues |

The five grids include two generated puzzles, [Tdoku](https://github.com/t-dillon/tdoku)
`puzzles5_forum_hardest_1905_11+` #2 and `puzzles2_17_clue` #20358, and
the [second grid in this discussion](https://www.reddit.com/r/sudoku/comments/1awt9ul/help_with_se_rating_on_two_puzzles/).

## Historical validation

Development comparisons covered 19,269 puzzles and 1,276,348 steps from
the [Java reference](../README.md#attribution). We also checked full,
pearl and diamond outputs on 2,061 boards.

### One variable proof length

In stage 5, Java’s unordered traversal changed one proof length without
changing any of the 186 ratings or choices. The fixture uses a fixed
cell order for reproducibility. On the original stress grid, all 216
ratings and the first choice matched, with four proof lengths differing.
