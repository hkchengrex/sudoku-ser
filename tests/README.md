# Testing sudoku-ser

## Release checks

Run from the project root with Python on PATH for the CLI tests.
Add `-DBUILD_SHARED_LIBS=ON` to build a shared library.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

After installing the wheel, run `python -I tests/check_binding.py`.

## Fixtures

| File | Coverage |
| --- | --- |
| [paths.txt](paths.txt) | 480 steps across five puzzles |
| [dynamic.txt](dynamic.txt) | 177 stage 4 deductions |
| [nested.txt](nested.txt) | 186 stage 5 deductions |

The grids come from two generated puzzles, [Tdoku](https://github.com/t-dillon/tdoku)
`puzzles5_forum_hardest_1905_11+` #2 and `puzzles2_17_clue` #20358, and
the [second puzzle in this discussion](https://www.reddit.com/r/sudoku/comments/1awt9ul/help_with_se_rating_on_two_puzzles/).

## Historical validation

We compared 1,276,348 steps across 19,269 puzzles with the
[Java reference](../README.md#attribution). The CLI ratings matched
on all 2,061 benchmark puzzles.

### One variable proof length

Java’s cell order changed one stage 5 proof length without affecting the
rating. The fixture uses row order to match C.
