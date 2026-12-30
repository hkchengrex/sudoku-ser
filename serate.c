// SPDX-License-Identifier: MIT

// Native implementation of the Sudoku Explainer 1.2.1.3 rating rules.
#include "serate.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef uint16_t Mask;
typedef __uint128_t Cells;
enum { FULL = 511, NC = 729 };
#define EACH(x, m) for (unsigned x = (m); x; x &= x - 1)
static inline int first(unsigned m) { return __builtin_ctz(m); }
static inline int size(unsigned m) { return __builtin_popcount(m); }
static inline int one(unsigned m) { return m && !(m & (m - 1)); }
static inline int bit(int d) { return 1 << d; }
static inline int code(int p, int d) { return p * 9 + d + 1; }

// Unit order for chaining and peer traversal is box, row, column.
// Most earlier techniques examine columns before rows.
typedef uint64_t Effect __attribute__((vector_size(32)));
static Effect position_bit[NC];
static Cells peers[81];
static uint8_t cell[27][9], house[81][3], slot[81][3], peer[81][20], sees[81][81];
static const int scan[3] = {0, 18, 9};
typedef struct {
    uint8_t u, v, also[2];
    Mask from, to, other[2];
} Intersection;
enum { LINE_COUNT = 108, NO_LOCK = 9 * LINE_COUNT };
static Intersection lines[LINE_COUNT];
static uint8_t line_of[27][512];
typedef struct {
    int n;
    Mask m[126];
} Comb;
static Comb sets[5][512];

static void initialize(void) {
    for (int i = 0; i < NC; ++i) position_bit[i][(i >> 6) & 3] = UINT64_C(1) << (i & 63);
    for (int p = 0; p < 81; ++p) {
        int r = p / 9, c = p % 9;
        house[p][0] = r / 3 * 3 + c / 3;
        house[p][1] = 9 + r;
        house[p][2] = 18 + c;
        slot[p][0] = r % 3 * 3 + c % 3;
        slot[p][1] = c;
        slot[p][2] = r;
        for (int i = 0; i < 3; ++i) cell[house[p][i]][slot[p][i]] = p;
    }
    Mask both[27][27] = {{0}};
    for (int p = 0; p < 81; ++p) {
        int n = 0;
        peers[p] = 0;
        memset(sees[p], 0, 81);
        for (int i = 0; i < 3; ++i) {
            int u = house[p][i];
            for (int j = 0; j < 3; ++j) both[u][house[p][j]] |= bit(slot[p][i]);
            for (int j = 0; j < 9; ++j) {
                int q = cell[u][j];
                if (q != p && !sees[p][q]) {
                    peer[p][n++] = q;
                    sees[p][q] = 1;
                    peers[p] |= (Cells)1 << q;
                }
            }
        }
    }
    int count = 0;
    memset(line_of, 255, sizeof(line_of));
    for (int k = 0; k < 4; ++k) {
        int a = k < 2 ? 0 : scan[k - 1], b = k < 2 ? scan[k + 1] : 0;
        for (int u = a; u < a + 9; ++u)
            for (int v = b; v < b + 9; ++v)
                if (both[u][v]) {
                    Intersection *m = &lines[count++];
                    m->u = u;
                    m->v = v;
                    m->from = both[u][v];
                    m->to = both[v][u];
                    for (int mask = m->from; mask; mask = (mask - 1) & m->from)
                        if (!one(mask)) line_of[u][mask] = count - 1;
                    int n = 0;
                    for (int w = a; w < a + 9; ++w)
                        if (w != u && both[w][v]) {
                            m->also[n] = w;
                            m->other[n++] = both[w][v];
                        }
                }
    }
    memset(sets, 0, sizeof(sets));
    for (int x = 1; x <= FULL; ++x)
        for (int m = 1; m <= x; ++m) {
            int k = size(m);
            if (k <= 4 && (m & x) == m) {
                Comb *list = &sets[k][x];
                list->m[list->n++] = m;
            }
        }
}

void ser_init(void) {
    static atomic_int state = 0;
    if (atomic_load_explicit(&state, memory_order_acquire) == 2) return;
    int expected = 0;
    if (atomic_compare_exchange_strong(&state, &expected, 1)) {
        initialize();
        atomic_store_explicit(&state, 2, memory_order_release);
    } else {
        while (atomic_load_explicit(&state, memory_order_acquire) != 2) {
        }
    }
}

typedef struct {
    Mask c[81], pos[27][9], live[27], singles[27];
    int left;
    // Each unsuccessful pass only needs to revisit affected constraints.
    // Set bits conservatively when an elimination can affect more than one.
    Cells dirty_pair, dirty_triple;
    unsigned dirty_units;
    Mask dirty_digits, dirty_nishio;
    Mask dirty_x;
    int dirty_y;
} State;
typedef struct {
    int rating, place, n, len, tie;
    double exact;
    int rm[NC];
} Hint;

static void from_masks(State *a, const Mask *m) {
    memset(a, 0, sizeof(*a));
    a->dirty_x = a->dirty_nishio = a->dirty_digits = FULL;
    a->dirty_units = (1u << 27) - 1;
    a->dirty_y = 1;
    a->dirty_pair = a->dirty_triple = ~(Cells)0;
    for (int p = 0; p < 81; ++p)
        if (m[p]) {
            a->c[p] = m[p];
            ++a->left;
            for (int i = 0; i < 3; ++i) {
                int u = house[p][i], b = bit(slot[p][i]);
                a->live[u] |= b;
                EACH (x, m[p]) a->pos[u][first(x)] |= b;
            }
        }
    for (int u = 0; u < 27; ++u)
        for (int d = 0; d < 9; ++d)
            if (one(a->pos[u][d])) a->singles[u] |= bit(d);
}

static int read_board(State *a, const uint8_t *puzzle) {
    Mask seen[27] = {0}, mask[81] = {0};
    for (int p = 0; p < 81; ++p)
        if (puzzle[p]) {
            if (puzzle[p] > 9) return 0;
            int b = bit(puzzle[p] - 1);
            for (int i = 0; i < 3; ++i) {
                int u = house[p][i];
                if (seen[u] & b) return 0;
                seen[u] |= b;
            }
        }
    for (int p = 0; p < 81; ++p)
        if (!puzzle[p]) {
            mask[p] = FULL & ~(seen[house[p][0]] | seen[house[p][1]] | seen[house[p][2]]);
            if (!mask[p]) return 0;
        }
    from_masks(a, mask);
    return 1;
}

static inline void erase(State *a, int p, int d) {
    a->c[p] &= ~bit(d);
    a->dirty_x |= bit(d);
    a->dirty_digits |= bit(d);
    a->dirty_nishio |= bit(d);
    int count = size(a->c[p]);
    if (count <= 2) a->dirty_y = 1;
    Cells self = (Cells)1 << p;
    a->dirty_triple |= self | (count <= 3 ? peers[p] : 0);
    a->dirty_pair |= self | (count <= 2 ? peers[p] : 0);
    a->dirty_units |= bit(house[p][0]) | bit(house[p][1]) | bit(house[p][2]);
    for (int i = 0; i < 3; ++i) {
        int u = house[p][i];
        int m = (a->pos[u][d] &= ~bit(slot[p][i]));
        if (one(m)) a->singles[u] |= bit(d);
        if (!m) a->singles[u] &= ~bit(d);
    }
}

static int place_digit(State *a, int p, int d) {
    if (!(a->c[p] & bit(d))) return 0;
    EACH (x, a->c[p]) erase(a, p, first(x));
    for (int i = 0; i < 3; ++i) {
        int u = house[p][i];
        a->live[u] &= ~bit(slot[p][i]);
        EACH (x, a->pos[u][d]) {
            int q = cell[u][first(x)];
            erase(a, q, d);
            if (!a->c[q]) return 0;
        }
    }
    --a->left;
    return 1;
}

// Only the checked API and the command line need this independent search.
// It stops at the second completion. No search result influences a rating.
typedef struct {
    State state;
    Mask needed[27];
} Check;

static int count_solutions(Check *c, int limit) {
    State *a = &c->state;
    while (a->left) {
        int best = 10, p = -1, unit = -1, digit = -1;
        for (int i = 0; i < 81; ++i) {
            if (!a->c[i]) continue;
            int n = size(a->c[i]);
            if (n < best) {
                best = n;
                p = i;
                if (n == 1) break;
            }
        }
        if (best > 1) {
            for (int u = 0; u < 27 && best > 1; ++u) {
                EACH (x, c->needed[u]) {
                    int d = first(x), n = size(a->pos[u][d]);
                    if (!n) return 0;
                    if (n < best) {
                        best = n;
                        unit = u;
                        digit = d;
                        if (n == 1) break;
                    }
                }
            }
        }
        int total = 0;
        EACH (x, unit < 0 ? a->c[p] : a->pos[unit][digit]) {
            int at = unit < 0 ? p : cell[unit][first(x)], d = unit < 0 ? first(x) : digit;
            Check copy, *next = c;
            if (best > 1) {
                copy = *c;
                next = &copy;
            }
            for (int k = 0; k < 3; ++k) next->needed[house[at][k]] &= ~bit(d);
            if (!place_digit(&next->state, at, d)) {
                if (best == 1) return 0;
                continue;
            }
            if (best == 1) break;
            total += count_solutions(next, limit - total);
            if (total >= limit) return total;
        }
        if (best > 1) return total;
    }
    return 1;
}

static int validate(const State *a, const uint8_t *puzzle) {
    Check c = {.state = *a};
    for (int u = 0; u < 27; ++u) c.needed[u] = FULL;
    for (int p = 0; p < 81; ++p)
        if (puzzle[p]) {
            for (int j = 0; j < 3; ++j) c.needed[house[p][j]] &= ~bit(puzzle[p] - 1);
        }
    int count = count_solutions(&c, 2);
    return count == 1 ? 0 : count == 2 ? SER_AMBIGUOUS : SER_INVALID;
}

static int apply_hint(State *a, const Hint *h) {
    int changed = 0;
    for (int i = 0; i < h->n; ++i) {
        int q = h->rm[i] - 1, p = q / 9, d = q % 9;
        if (a->c[p] & bit(d)) {
            changed = 1;
            erase(a, p, d);
            if (!a->c[p]) return 0;
        }
    }
    if (h->place) {
        int q = h->place - 1;
        return place_digit(a, q / 9, q % 9);
    }
    return changed;
}

static inline void drop(Hint *h, int p, int mask) {
    EACH (m, mask) h->rm[h->n++] = code(p, first(m));
}

#include "sets.h"
#include "unique.h"
#include "chains.h"

static int next_hint(State *a, Hint *h, Arena *w) {
    h->exact = 0;
    h->rating = h->place = h->n = h->len = h->tie = 0;
    int score = basic(a, h);
    if (score) return score;
    a->dirty_digits = 0;
    a->dirty_units = 0;
    score = unique_loop(a, h);
    if (score) return score;
    if (tuple(a, h, 4, 0, 0)) return 50;
    if (fish(a, h, 4)) return 52;
    if (tuple(a, h, 4, 1, 0)) return 54;
    score = bug(a, h);
    if (score) return score;
    if (aligned(a, h, 2)) return 62;
    a->dirty_pair = 0;
    return chains(a, h, w);
}

static int rate_one(const uint8_t *puzzle, int mode, SerRating *out, int *trace, int cap, Arena *w,
                    int check) {
    *out = (SerRating){0};
    if (trace) {
        if (cap < 1) return SER_BUFFER;
        trace[0] = 0;
    }
    State state;
    if (!puzzle || !read_board(&state, puzzle)) return SER_INVALID;
    if (check) {
        int error = validate(&state, puzzle);
        if (error) return error;
    }
    double peak = 0, diamond = 0, pearl = 0;
    while (state.left) {
        Hint h;
        int score = next_hint(&state, &h, w);
        if (score < 0) return score;
        if (!score || score == SER_UNSOLVED) return out->rating = SER_UNSOLVED;
        if (trace) {
            if (cap < h.n + 6) return SER_BUFFER;
            *trace++ = score;
            *trace++ = h.place;
            *trace++ = h.len;
            *trace++ = h.tie;
            *trace++ = h.n;
            memcpy(trace, h.rm, sizeof(int) * h.n);
            trace += h.n;
            cap -= 5 + h.n;
            *trace = 0;
        }
        if (!apply_hint(&state, &h)) return SER_CONTRADICTION;
        if (score > out->rating) out->rating = score;
        // Filters compare the original unrounded difficulty. Two chain
        // lengths can have the same printed rating and differ as doubles.
        double value = h.exact ? h.exact : score / 10.0;
        if (value > peak) peak = value;
        if (!diamond) {
            out->diamond = score;
            diamond = peak;
        }
        if (!pearl) {
            if (h.place) {
                if (mode == SER_DIAMOND && peak > diamond) return out->rating = SER_UNSOLVED;
                out->pearl = out->rating;
                pearl = peak;
            }
        } else if (mode != SER_FULL && peak > pearl)
            return out->rating = SER_UNSOLVED;
    }
    return out->rating;
}

static void batch(const uint8_t *p, int n, int *out, int check) {
    if (!p || !out) return;
    ser_init();
    Arena w = {0};
    SerRating rating;
    for (int i = 0; i < n; ++i, p += 81)
        out[i] = rate_one(p, SER_FULL, &rating, NULL, 0, &w, check);
    free(w.branch);
}

void ser_rate(const uint8_t *p, int n, int *out) { batch(p, n, out, 1); }
void ser_rate_unique(const uint8_t *p, int n, int *out) { batch(p, n, out, 0); }

int ser_score(const uint8_t *p, int mode, SerRating *out) {
    if (!out || (mode != SER_FULL && mode != SER_PEARL && mode != SER_DIAMOND)) return SER_INVALID;
    ser_init();
    Arena w = {0};
    int answer = rate_one(p, mode, out, NULL, 0, &w, 1);
    free(w.branch);
    return answer;
}

int ser_trace(const uint8_t *p, int *out, int cap) {
    if (!out) return SER_BUFFER;
    ser_init();
    Arena w = {0};
    SerRating rating;
    int answer = rate_one(p, SER_FULL, &rating, out, cap, &w, 1);
    free(w.branch);
    return answer;
}
