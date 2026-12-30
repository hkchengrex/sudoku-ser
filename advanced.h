// SPDX-License-Identifier: MIT

// The five increasingly expensive stages after ordinary dynamic chains.
// Level 1 adds local techniques, 2 adds unary chains, 3 adds multiple
// chains, 4 uses dynamic chains, 5 also allows level 2 inside level 5.
#pragma once
#include "proof.h"
#include "inner.h"
#include "loops.h"

// Inside a branch, the next search is called once per candidate and
// often repeatedly as its grid changes. Reuse the same proof storage
// at that depth. Only the visited literals need resetting between calls.
typedef struct {
    Proof *all;
    int capacity;
    History *history;
} ProofStorage;

static void release_storage(ProofStorage *w) {
    free(w->all);
    free(w->history);
}

static int search_detailed(Receiver *dst, const Graph *g, int dynamic, int level, ProofStorage *w);

static int add_chain_effects(Proof *branch, Receiver *dst) {
    if (dst->error) return dst->error;
    if (dst->n > 1) qsort(dst->items, dst->n, sizeof(*dst->items), compare_inference);
    for (int i = 0; i < dst->n; ++i) queue_inference(branch, dst->items[i]);
    return 0;
}

static int deepen(const State *start, const State *a, Proof *branch, int level, ProofStorage *w) {
    int before = branch->n_off;
    if (inner_lock(start, a, branch)) return SER_NOMEM;
    if (before != branch->n_off) return 0;
    if (inner_pairs(start, a, branch, 1)) return SER_NOMEM;
    if (before != branch->n_off) return 0;
    if (inner_pairs(start, a, branch, 0)) return SER_NOMEM;
    if (before != branch->n_off) return 0;
    if (inner_fish(start, a, branch)) return SER_NOMEM;
    if (level == 1 || before != branch->n_off) return 0;

    Graph g;
    build_graph(a, &g);
    if (!w->history) w->history = malloc(sizeof(*w->history));
    if (!w->history) return SER_NOMEM;
    int error = 0;
    for (int pass = 0; pass < 1 + (level == 3 || level == 5); ++pass) {
        Receiver dst = {.outer = start, .state = a, .history = w->history};
        if (level < 4 && !pass)
            inner_unary(&dst, &g);
        else
            error = search_detailed(&dst, &g, level >= 4, level == 5 && pass ? 2 : 0, w);
        if (!error) error = add_chain_effects(branch, &dst);
        release_hints(&dst);
        if (error || before != branch->n_off) break;
    }
    return error;
}

// Return as soon as a contradiction is found. The last assertion is
// part of the contradiction but is absent from the closure used for
// cell, region and binary reductions.
static inline int imply(Proof *b, int lit, int cause, int parent) {
    int other = lit < NC ? lit + NC : lit - NC;
    if (b->why[other].cause) {
        b->why[lit] = (Reason){cause, parent};
        b->conflict = lit + 1;
        return 1;
    }
    if (!b->why[lit].cause) enqueue(b, lit, cause, parent);
    return 0;
}

static int walk(const State *start, const Graph *g, Proof *b, int src, int dynamic, int level,
                ProofStorage *inner) {
    State a = *start;
    enqueue(b, src, ASSUME, 0);
    int on = 0, off = 0;
    do {
        while (on < b->n_on || off < b->n_off) {
            if (on < b->n_on) {
                int q = b->order[on++];
                const Links *v = &g->links[q];
                for (int i = 0; i < v->nw; ++i) {
                    int r = v->weak[i];
                    if (b->why[NC + r].cause) continue;
                    if (imply(b, NC + r, CELL_LINK, q)) return 0;
                }
            } else {
                int lit = b->order[NC + off++], q = lit - NC, p = q / 9, d = q % 9;
                int rest = a.c[p] & ~bit(d);
                if (one(rest) && imply(b, 9 * p + first(rest), CELL_LINK, lit)) return 0;
                if (dynamic) a.c[p] = rest;
                for (int k = 0; k < 3; ++k) {
                    int u = house[p][k];
                    int places = a.pos[u][d] & ~bit(slot[p][k]);
                    if (one(places) && imply(b, 9 * cell[u][first(places)] + d, BOX_LINK + k, lit))
                        return 0;
                    if (dynamic) a.pos[u][d] = places;
                }
            }
        }
        if (!level) break;
        int error = deepen(start, &a, b, level, inner);
        if (error) return error;
    } while (off < b->n_off);
    return 0;
}

static void contradiction(Receiver *dst, const Proof *b, int result, double base) {
    int q = (b->conflict - 1) % NC;
    begin_proof(dst->history);
    collect_target(dst, b, q, ASSUME);
    collect_target(dst, b, NC + q, ASSUME);
    offer_literal(dst, result, base, 7);
}

static void reduction(Receiver *dst, Proof **options, int n, double base, int key, int cause) {
    const Proof *first_branch = options[0];
    for (int on = 1; on >= 0; --on) {
        int count = on ? first_branch->n_on : first_branch->n_off;
        for (int i = 0; i < count; ++i) {
            int lit = first_branch->order[on ? i : NC + i];
            int j = 1;
            for (; j < n; ++j) {
                if (!options[j]->why[lit].cause || options[j]->conflict == lit + 1) break;
            }
            if (j < n) continue;
            begin_proof(dst->history);
            for (int k = 0; k < n; ++k) collect_target(dst, options[k], lit, cause);
            offer_literal(dst, lit, base, key);
        }
    }
}

// Cache the positive proof for reuse across all reductions. Negative
// proofs are needed only for a single binary comparison.
static int search_detailed(Receiver *dst, const Graph *g, int dynamic, int level, ProofStorage *w) {
    const State *a = dst->state;
    double base = dynamic ? 8.5 + level * 0.5 : 8.0;
    if (w->capacity <= g->n) {
        int capacity = g->n + 32;
        Proof *next = realloc(w->all, capacity * sizeof(*next));
        if (!next) return SER_NOMEM;
        memset(next + w->capacity, 0, (capacity - w->capacity) * sizeof(*next));
        w->all = next;
        w->capacity = capacity;
    }
    Proof *all = w->all;
    ProofStorage inner = {0};
    int error = 0;
    Proof *neg = all + g->n;
    for (int i = 0; i < g->n; ++i) {
        error = walk(a, g, all + i, g->active[i], dynamic, level, &inner);
        if (error) goto done;
    }
    for (int p = 0; p < 81; ++p) {
        int cardinality = size(a->c[p]);
        if (cardinality < (dynamic ? 2 : 3)) continue;
        Proof *values[9];
        int n = 0;
        EACH (x, a->c[p]) {
            int d = first(x), q = 9 * p + d;
            Proof *pos = all + g->index[q];
            values[n++] = pos;
            if (dynamic) {
                if (pos->conflict) contradiction(dst, pos, NC + q, base);
                if (level || g->links[q].ns) {
                    error = walk(a, g, neg, NC + q, 1, level, &inner);
                    if (error) goto done;
                    if (neg->conflict) contradiction(dst, neg, q, base);
                    if (cardinality >= 3) {
                        Proof *pair[2] = {pos, neg};
                        reduction(dst, pair, 2, base, 1, ASSUME);
                    }
                    release_proof(neg);
                }
            }
            for (int j = 0; j < 3; ++j) {
                int u = house[p][j], where = a->pos[u][d];
                if (one(where) || first(where) != slot[p][j]) continue;
                Proof *region[9];
                int count = 0;
                EACH (y, where) {
                    int r = 9 * cell[u][first(y)] + d;
                    region[count++] = all + g->index[r];
                }
                reduction(dst, region, count, base, 6, BOX_LINK + j);
            }
        }
        reduction(dst, values, n, base, 5, CELL_LINK);
    }
done:
    for (int i = 0; i <= g->n; ++i) release_proof(all + i);
    release_storage(&inner);
    return error ? error : dst->error;
}

static int advanced(const State *a, const Graph *g, Best *best) {
    ProofStorage w = {.history = malloc(sizeof(History))};
    if (!w.history) return SER_NOMEM;
    Receiver dst = {.state = a, .best = best, .history = w.history};
    int score = 0;
    for (int level = 1; level <= 5; ++level) {
        int error = search_detailed(&dst, g, 1, level, &w);
        score = error ? error : best->hint->rating;
        if (score) break;
    }
    release_storage(&w);
    return score ? score : SER_UNSOLVED;
}
