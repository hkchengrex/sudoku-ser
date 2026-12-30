// SPDX-License-Identifier: MIT

// Standalone API for the classic 9x9 Sudoku Explainer rating rules.
// All boards are 81 bytes in row-major order. 0 denotes a blank, 1..9 a clue.
// All ratings are integer tenths, e.g. 97 means 9.7.
#ifndef SERATE_H
#define SERATE_H
#include <stdint.h>

#if defined(_WIN32) && defined(SERATE_BUILD)
#define SER_API __declspec(dllexport)
#else
#define SER_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define SER_RULES_VERSION "1.2.1.3"

enum {
    SER_FULL = 0,
    SER_PEARL = 'p',
    SER_DIAMOND = 'd',
    SER_UNSOLVED = 200,
    SER_INVALID = -1,
    SER_BUFFER = -2,
    SER_CONTRADICTION = -3,
    SER_AMBIGUOUS = -5,
    SER_NOMEM = -6,
    SER_TRACE_CAPACITY = 6 * 729 + 1
};

typedef struct {
    int rating;  // maximum over the whole solve, or 200 if stopped
    int pearl;   // maximum through the first placement, inclusive
    int diamond; // first deduction
} SerRating;

// Optional eager initialization. All entry points are thread-safe.
SER_API void ser_init(void);

// Check for exactly one solution, then return the rating or a negative
// error. Mode selects full rating or one of the two early-exit filters.
SER_API int ser_score(const uint8_t *puzzle, int mode, SerRating *out);

// A zero-terminated sequence of [score, placement, chain length, sort key,
// removal count, removals...]. Candidate IDs are 9 * cell + digit, where
// cell is zero based and digit is 1..9. A zero placement means elimination.
// Capacity is in ints. Returns the full rating or an error code.
SER_API int ser_trace(const uint8_t *puzzle, int *out, int capacity);

// Batch input is contiguous, with one result per puzzle. The _unique
// variant skips solution counting for generators which already proved
// uniqueness. Its input must consist only of uniquely solvable puzzles.
SER_API void ser_rate(const uint8_t *puzzles, int count, int *out);
SER_API void ser_rate_unique(const uint8_t *puzzles, int count, int *out);

#ifdef __cplusplus
}
#endif
#endif
