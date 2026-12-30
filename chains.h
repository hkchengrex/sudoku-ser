// SPDX-License-Identifier: MIT

// A candidate is numbered 9 * cell + digit (zero based). An on assertion
// excludes every weak neighbor. Removing a candidate asserts its strong
// neighbors. Both lists must preserve the reference solver's traversal order.
typedef struct {
    uint16_t weak[28], strong[4];
    uint8_t nw, ns, values, pair;
} Links;
typedef struct {
    Links links[NC];
    uint16_t active[NC], index[NC];
    int n;
} Graph;

static void build_graph(const State *a, Graph *g) {
    int n = 0;
    for (int p = 0; p < 81; ++p)
        EACH (m, a->c[p]) {
            int d = first(m), q = 9 * p + d;
            g->active[n] = q;
            g->index[q] = n++;
            Links *v = &g->links[q];
            int w = 0, s = 0;
            EACH (x, a->c[p] ^ bit(d)) v->weak[w++] = 9 * p + first(x);
            if (w == 1) v->strong[s++] = v->weak[0];
            v->values = w;
            v->pair = s;
            for (int i = 0; i < 3; ++i) {
                int u = house[p][i], rest = a->pos[u][d] ^ bit(slot[p][i]);
                if (one(rest)) v->strong[s++] = 9 * cell[u][first(rest)] + d;
                EACH (x, rest) {
                    int r = cell[u][first(x)];
                    if (!i || house[r][0] != house[p][0]) v->weak[w++] = 9 * r + d;
                }
            }
            v->nw = w;
            v->ns = s;
        }
    g->n = n;
}

// Java compares unrounded doubles first, followed by length and technique.
// Repeated additions matter when two different bases round to the same tenth.
typedef struct {
    Hint *hint;
    double difficulty;
} Best;

static inline double difficulty(double base, int len) {
    double extra = 0.0;
    int limit = 4;
    while (len - 2 > limit) {
        extra += 0.1;
        limit += limit / 2;
        if (len - 2 <= limit) break;
        extra += 0.1;
        limit += limit / 3;
    }
    return base + extra;
}
static inline int better(const Best *b, double score, int len, int key) {
    if (score != b->difficulty) return score < b->difficulty;
    if (len != b->hint->len) return len < b->hint->len;
    return key < b->hint->tie;
}
static inline void save_rank(Best *b, double score, int len, int key) {
    Hint *h = b->hint;
    b->difficulty = score;
    h->exact = score;
    h->rating = (int)(score * 10 + 0.5);
    h->len = len;
    h->tie = key;
}
static inline void save_conclusion(const State *a, Best *b, double score, int len, int key, int q,
                                   int on) {
    Hint *h = b->hint;
    h->place = h->n = 0;
    if (on) {
        h->place = q + 1;
        drop(h, q / 9, a->c[q / 9] ^ bit(q % 9));
    } else
        h->rm[h->n++] = q + 1;
    save_rank(b, score, len, key);
}
static inline void conclusion(const State *a, Best *b, double base, int len, int key, int q,
                              int on) {
    double score = difficulty(base, len);
    if (better(b, score, len, key)) save_conclusion(a, b, score, len, key, q, on);
}

typedef struct {
    uint16_t off, on;
} LinkPair;
typedef struct {
    int begin[NC], end[NC];
    uint16_t seen[NC], parent[NC], via[NC], queue[NC], conflict[NC];
    // A two-step edge is an on -> off -> on implication.
    // Each two-candidate cell or house-digit pair contributes two
    // directed strong links. Each can follow at most 28 weak links.
    LinkPair edge[2 * (81 + 27 * 9) * 28];
} Paths;

static void cycle(const Graph *g, const Paths *t, Best *b, int src, int end, int via, int len,
                  int key, double score) {
    // Every cell in the loop is excluded, even if another of its values is
    // a common neighbor of the two alternating sets.
    uint8_t excluded[81] = {0};
    Mask neighbors[81] = {0};
    for (int r = end, w = via;; w = t->via[r], r = t->parent[r]) {
        excluded[r / 9] = excluded[w / 9] = 1;
        if (r == src) break;
        if (t->via[r] == via) return; // this off assertion is already an ancestor
    }
    for (int r = end;; r = t->parent[r]) {
        const Links *v = &g->links[r];
        for (int i = v->values; i < v->nw; ++i) {
            int q = v->weak[i];
            neighbors[q / 9] |= bit(q % 9);
        }
        if (r == src) break;
    }
    Hint *h = b->hint;
    int found = 0;
    for (int r = end, w = via;; w = t->via[r], r = t->parent[r]) {
        const Links *v = &g->links[w];
        for (int i = v->values; i < v->nw; ++i) {
            int q = v->weak[i], p = q / 9;
            if (!excluded[p] && (neighbors[p] & bit(q % 9))) {
                if (!found++) h->n = h->place = 0;
                neighbors[p] ^= bit(q % 9);
                h->rm[h->n++] = q + 1;
            }
        }
        if (r == src) break;
    }
    if (found) save_rank(b, score, len, key);
}

// Negative consequences of each possible starting assumption. In a
// static chain every positive assertion also implies all its weak
// neighbors are false. If the sets of removals have no common member,
// neither sign can yield a reduction. The bit index wraps for boards
// with over 256 candidates, which can only cause extra exact checks.
// Passing a 256-bit vector by value would require an AVX calling
// convention on x86. Keep it local so baseline CPUs can use narrower SIMD.
static inline int any_effect(const Effect *set) {
    Effect x = *set;
    return (x[0] | x[1] | x[2] | x[3]) != 0;
}
static inline int overlap(const Effect *a, const Effect *b) {
    Effect both = *a & *b;
    return any_effect(&both);
}
static inline int same_effect(const Effect *a, const Effect *b) {
    Effect change = *a ^ *b;
    return !any_effect(&change);
}

static void reachability(const Graph *g, const Paths *t, Effect *effects) {
    int active[NC], n = 0;
    for (int i = 0; i < g->n; ++i) {
        int q = g->active[i];
        const Links *v = &g->links[q];
        if (v->ns) active[n++] = q;
        Effect set = {0};
        for (int j = 0; j < v->nw; ++j) set |= position_bit[g->index[v->weak[j]]];
        effects[q] = set;
    }
    Effect change;
    do {
        change = (Effect){0};
        for (int i = 0; i < n; ++i) {
            int q = active[i];
            Effect before = effects[q], after = before;
            for (int j = t->begin[q]; j < t->end[q]; ++j) after |= effects[t->edge[j].on];
            change |= before ^ after;
            effects[q] = after;
        }
    } while (any_effect(&change));
    // Passive starts cannot be reached as positive consequences.
    for (int i = 0; i < g->n; ++i) {
        int q = g->active[i];
        const Links *v = &g->links[q];
        if (v->ns) continue;
        Effect after = effects[q];
        for (int j = t->begin[q]; j < t->end[q]; ++j) after |= effects[t->edge[j].on];
        effects[q] = after;
    }
}

// A useful cycle eliminates a value under either truth value of
// every member. At the start node, at least one strong neighbor must
// therefore share a negative consequence with it. A direct forcing
// chain instead proves the assumption itself is false.
enum { MAY_CYCLE = 1, MAY_FORCE = 2 };
static inline int useful(const Graph *g, const Paths *t, const Effect *effects, int src) {
    int i = g->index[src];
    const Effect *e = &effects[src];
    if (overlap(e, &position_bit[i])) return MAY_FORCE;
    const Links *v = &g->links[src];
    for (int j = 0; j < v->ns; ++j) {
        if (!overlap(e, &effects[v->strong[j]])) continue;
        // A cycle is possible only within a strongly connected
        // component. Its members have identical consequences.
        for (int k = t->begin[src]; k < t->end[src]; ++k)
            if (same_effect(e, &effects[t->edge[k].on])) return MAY_CYCLE;
        break;
    }
    return 0;
}

enum { X_CHAIN = 2, Y_CHAIN = 3, XY_CHAIN = 4 };
static inline __attribute__((always_inline)) void build_edges(const Graph *g, Paths *t, int mode,
                                                              int dirty) {
    int use_x = mode != Y_CHAIN, use_y = mode != X_CHAIN;
    int count = 0;
    for (int i = 0; i < g->n; ++i) {
        int q = g->active[i];
        const Links *v = &g->links[q];
        if ((!use_x && !v->pair) || (!use_y && !(dirty & bit(q % 9)))) continue;
        t->begin[q] = count;
        for (int j = use_y && use_x ? 0 : v->values; j < v->nw; ++j) {
            int w = v->weak[j];
            const Links *u = &g->links[w];
            int stop = use_x ? u->ns : u->pair;
            for (int k = use_y ? 0 : u->pair; k < stop; ++k) {
                int r = u->strong[k];
                if (r != q) t->edge[count++] = (LinkPair){w, r};
            }
        }
        t->end[q] = count;
    }
}

// Inlining specializes the traversal to the three modes.
static inline __attribute__((always_inline)) void unary(const State *a, const Graph *g, Paths *t,
                                                        Effect *effects, Best *b, int mode) {
    int use_x = mode != Y_CHAIN, use_y = mode != X_CHAIN;
    double loop_base = mode == XY_CHAIN ? 7.0 : 6.5;
    double force_base = mode == XY_CHAIN ? 7.0 : 6.6;
    if (b->difficulty < loop_base) return;
    build_edges(g, t, mode, a->dirty_x);
    if (mode == XY_CHAIN) reachability(g, t, effects);
    memset(t->seen, 0, sizeof(t->seen));
    memset(t->conflict, 0, sizeof(t->conflict));
    int best_src = NC, neg_src = NC, neg_len = 2 * NC + 2;
    for (int i = 0; i < g->n; ++i) {
        int src = g->active[i], stamp = i + 1;
        const Links *v = &g->links[src];
        if ((!use_x && !v->pair) || (!use_y && !(a->dirty_x & bit(src % 9))) ||
            t->begin[src] == t->end[src])
            continue;
        int kind = mode == XY_CHAIN ? useful(g, t, effects, src) : MAY_CYCLE;
        if (!kind) continue;
        if (use_x)
            for (int j = use_y ? 0 : v->values; j < v->nw; ++j) t->conflict[v->weak[j]] = stamp;
        t->seen[src] = stamp;
        t->queue[0] = src;
        int force = 0, start = 0, n = 1;
        double before = b->difficulty;
        int old_len = b->hint->len;
        for (int len = 2; start < n; len += 2) {
            if (b->hint->len && len > b->hint->len &&
                (mode == XY_CHAIN || difficulty(loop_base, len) >= b->difficulty))
                break;
            int stop = n;
            while (start < stop) {
                int q = t->queue[start++];
                if (use_x && t->conflict[q] == stamp) {
                    if (!force) force = len;
                    // If q is also a strong neighbor, removing q implies src.
                    // The same path therefore proves q. This accounts for all
                    // off-to-on chains without another search per candidate.
                    if (q < src && (len < neg_len || (len == neg_len && q < neg_src))) {
                        for (int j = use_y ? 0 : v->pair; j < v->ns; ++j) {
                            if (v->strong[j] == q) {
                                neg_len = len;
                                neg_src = q;
                                break;
                            }
                        }
                    }
                }
                for (int e = t->begin[q]; e < t->end[q]; ++e) {
                    int r = t->edge[e].on;
                    if (t->seen[r] != stamp) {
                        t->seen[r] = stamp;
                        if (mode == XY_CHAIN) {
                            // Every step on a forcing path still implies
                            // the conflict. Every step in a loop can return
                            // to the source and shares its consequences.
                            if (kind == MAY_FORCE ? !overlap(&effects[r], &position_bit[i])
                                                  : !same_effect(&effects[r], &effects[src]))
                                continue;
                        }
                        t->parent[r] = q;
                        t->via[r] = t->edge[e].off;
                        t->queue[n++] = r;
                    } else if (r == src && len >= 4 && t->edge[e].off != t->via[q]) {
                        double score = difficulty(loop_base, len);
                        if (better(b, score, len, mode))
                            cycle(g, t, b, src, q, t->edge[e].off, len, mode, score);
                    }
                }
            }
        }
        if (force) conclusion(a, b, force_base, force, mode, src, 0);
        if (b->difficulty != before || b->hint->len != old_len) best_src = src;
    }
    if (neg_src < NC) {
        // Negative chains tie after positive chains at the same source.
        double score = difficulty(force_base, neg_len);
        int earlier = neg_src < best_src && b->hint->tie == mode && b->hint->len == neg_len &&
                      b->difficulty == score;
        if (earlier || better(b, score, neg_len, mode))
            save_conclusion(a, b, score, neg_len, mode, neg_src, 1);
    }
}

#include "multiple.h"
#include "advanced.h"

static int chains(State *a, Hint *h, Arena *w) {
    Graph g;
    build_graph(a, &g);
    Best b = {h, 1e9};
    Paths t;
    Effect effects[NC];
    // An unsuccessful X pass stays valid for each unchanged digit.
    // Y cycles use only bivalue cells. If that set has not changed,
    // eliminations elsewhere can only shrink a cycle's removals.
    unary(a, &g, &t, effects, &b, X_CHAIN);
    if (!h->rating) a->dirty_x = 0;
    if (a->dirty_y) unary(a, &g, &t, effects, &b, Y_CHAIN);
    if (!h->rating) a->dirty_y = 0;
    unary(a, &g, &t, effects, &b, XY_CHAIN);
    if (h->rating) return h->rating;
    if (aligned(a, h, 3)) return 75;
    a->dirty_triple = 0;
    if (nishio_chains(a, &g, w, &b)) return h->rating;
    a->dirty_nishio = 0;
    int score = multiple(a, &g, effects, w, &b, 0);
    if (score) return score;
    score = multiple(a, &g, effects, w, &b, 1);
    return score ? score : advanced(a, &g, &b);
}
