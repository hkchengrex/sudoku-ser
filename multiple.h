// SPDX-License-Identifier: MIT

// Consequences of one assumption. The two queues share a buffer because
// the first contradiction stops the traversal. On consequences take priority.
// Positive and negative lengths encode the assertion's sign. In a dynamic
// chain a length can be expensive to compute, so defer it until a hint uses it.
enum { UNKNOWN_LENGTH = NC + 1, ROOT = -5 };
typedef struct {
    int on, off, conflict;
    uint16_t order[NC];
    int16_t length[NC], parent[NC];
} Branch;
typedef struct {
    Branch *branch;
    int capacity;
    uint32_t stamp, seen[NC];
} Arena;

// A simple implication has one parent. For an implication that became
// available after removals, the parents are *all* original alternatives
// except the survivor. Encode the constraint as -1 (cell) through -4
// (column), avoiding a separate allocation for every implication.
static int ancestry(const State *a, Arena *w, const Branch *b, int q, int parent) {
    uint16_t todo[NC];
    uint32_t stamp = ++w->stamp;
    int n = 0, count = 1;
    for (;;) {
        if (parent >= 0) {
            if (w->seen[parent] != stamp) {
                w->seen[parent] = stamp;
                ++count;
                q = parent;
                parent = b->parent[q];
                continue;
            }
        } else if (parent != ROOT) {
            int p = q / 9, d = q % 9, i = -2 - parent;
            int u = i < 0 ? -1 : house[p][i];
            int others = i < 0 ? a->c[p] ^ bit(d) : a->pos[u][d] ^ bit(slot[p][i]);
            EACH (x, others) {
                int r = i < 0 ? 9 * p + first(x) : 9 * cell[u][first(x)] + d;
                if (w->seen[r] != stamp) {
                    w->seen[r] = stamp;
                    todo[n++] = r;
                }
            }
        }
        if (!n) break;
        q = todo[--n];
        parent = b->parent[q];
        ++count;
    }
    return count;
}
static inline int length(const State *a, Arena *w, Branch *b, int q) {
    int len = b->length[q];
    if (abs(len) < UNKNOWN_LENGTH) return abs(len);
    int value = ancestry(a, w, b, q, b->parent[q]);
    b->length[q] = len > 0 ? value : -value;
    return value;
}

static inline void propagate(const State *a, const Graph *g, Arena *w, Branch *b, int src, int on,
                             int dynamic, int nishio) {
    int head = 0, tail = NC;
    Mask remaining[27][9], values[81];
    if (dynamic) {
        memcpy(remaining, a->pos, sizeof(remaining));
        if (!nishio) memcpy(values, a->c, sizeof(values));
    }
    memset(b->length, 0, sizeof(b->length));
    b->conflict = 0;
    b->on = 0;
    b->off = NC;
    b->length[src] = on ? 1 : -1;
    b->parent[src] = ROOT;
    if (on)
        b->order[b->on++] = src;
    else
        b->order[--b->off] = src;
    while (head < b->on || tail > b->off) {
        if (head < b->on) {
            int q = b->order[head++];
            const Links *v = &g->links[q];
            for (int i = nishio ? v->values : 0; i < v->nw; ++i) {
                int r = v->weak[i];
                if (b->length[r] > 0) {
                    if (dynamic) b->conflict = length(a, w, b, r) + length(a, w, b, q) + 1;
                    return;
                }
                if (b->length[r]) continue;
                b->length[r] = dynamic ? -UNKNOWN_LENGTH : -b->length[q] - 1;
                if (dynamic) b->parent[r] = q;
                b->order[--b->off] = r;
            }
        } else {
            int q = b->order[--tail];
            if (!dynamic) {
                const Links *v = &g->links[q];
                for (int i = 0; i < v->ns; ++i) {
                    int r = v->strong[i];
                    if (b->length[r] < 0) return;
                    if (b->length[r]) continue;
                    b->length[r] = 1 - b->length[q];
                    b->order[b->on++] = r;
                }
                continue;
            }
            int p = q / 9, d = q % 9;
            for (int i = nishio ? 0 : -1; i < 3; ++i) {
                int r, parent = q;
                if (i < 0) {
                    int rest = (values[p] ^= bit(d));
                    if (!one(rest)) continue;
                    r = p * 9 + first(rest);
                    if (size(a->c[p]) > 2) parent = -1;
                } else {
                    int u = house[p][i];
                    int rest = (remaining[u][d] ^= bit(slot[p][i]));
                    if (!one(rest)) continue;
                    r = cell[u][first(rest)] * 9 + d;
                    if (size(a->pos[u][d]) > 2) parent = -2 - i;
                }
                if (b->length[r] < 0) {
                    b->conflict = ancestry(a, w, b, r, parent) + length(a, w, b, r);
                    return;
                }
                if (b->length[r]) continue;
                b->length[r] = UNKNOWN_LENGTH;
                b->parent[r] = parent;
                b->order[b->on++] = r;
            }
        }
    }
}

// Find implications shared by every alternative, retaining the reference
// order of the consequences of the first alternative.
static void common(const State *a, Arena *w, Best *best, Branch **branches, int n, double base,
                   int key) {
    Branch *first_branch = branches[0];
    for (int positive = 1; positive >= 0; --positive) {
        int count = positive ? first_branch->on : NC - first_branch->off;
        for (int i = 0; i < count; ++i) {
            int q = first_branch->order[positive ? i : NC - 1 - i];
            int j = 1;
            for (; j < n; ++j) {
                int r = branches[j]->length[q];
                if (positive ? r <= 0 : r >= 0) break;
            }
            if (j < n) continue;
            int len = 0;
            for (j = 0; j < n; ++j) {
                len += length(a, w, branches[j], q);
                if (best->hint->len && len > best->hint->len) break;
            }
            if (j == n) conclusion(a, best, base, len, key, q, positive);
        }
    }
}

static int nishio_chains(const State *a, const Graph *g, Arena *w, Best *best) {
    Branch b;
    for (int i = 0; i < g->n; ++i) {
        int src = g->active[i];
        if (!(a->dirty_nishio & bit(src % 9))) continue;
        const Links *v = &g->links[src];
        for (int on = 1; on >= 0; --on) {
            if (!on && v->ns == v->pair) continue;
            propagate(a, g, w, &b, src, on, 1, 1);
            if (b.conflict) conclusion(a, best, 7.5, b.conflict, 7, src, !on);
        }
    }
    return best->hint->rating;
}

// Use the static closure to rule out empty intersections. For each
// surviving branch compute the exact path in the reference order.
// Dynamic implications can use new singles, so they always bypass this filter.
static inline void compare_all(const State *a, const Graph *g, Arena *w, Best *best,
                               Branch **options, int n, double base, int key, const Effect *effects,
                               uint8_t *seen) {
    if (effects) {
        Effect common_bits = effects[g->active[options[0] - w->branch]];
        for (int i = 1; i < n; ++i) common_bits &= effects[g->active[options[i] - w->branch]];
        if (!any_effect(&common_bits)) return;
        for (int i = 0; i < n; ++i) {
            int q = g->active[options[i] - w->branch];
            if (!seen[q]) {
                seen[q] = 1;
                propagate(a, g, w, options[i], q, 1, 0, 0);
            }
        }
    }
    common(a, w, best, options, n, base, key);
}

static int multiple(const State *a, const Graph *g, const Effect *effects, Arena *w, Best *best,
                    int dynamic) {
    double base = dynamic ? 8.5 : 8.0;
    if (g->n > w->capacity) {
        int capacity = g->n + 32;
        Branch *out = realloc(w->branch, capacity * sizeof(*out));
        if (!out) return SER_NOMEM;
        w->branch = out;
        w->capacity = capacity;
    }
    // The same assumption can occur in a cell reduction and in each of
    // three different region reductions. Compute it just once per position.
    uint8_t seen[NC] = {0};
    if (dynamic) {
        for (int i = 0; i < g->n; ++i) propagate(a, g, w, w->branch + i, g->active[i], 1, 1, 0);
    }
    for (int p = 0; p < 81; ++p) {
        int cardinality = size(a->c[p]);
        if (cardinality < (dynamic ? 2 : 3)) continue;
        Branch *by_value[9];
        int n = 0;
        EACH (x, a->c[p]) {
            int d = first(x), src = p * 9 + d;
            Branch *pos = w->branch + g->index[src];
            by_value[n++] = pos;
            if (dynamic) {
                Branch neg;
                if (pos->conflict) conclusion(a, best, base, pos->conflict, 7, src, 0);
                if (g->links[src].ns) {
                    propagate(a, g, w, &neg, src, 0, 1, 0);
                    if (neg.conflict) conclusion(a, best, base, neg.conflict, 7, src, 1);
                    if (cardinality >= 3) {
                        Branch *pair[2] = {pos, &neg};
                        common(a, w, best, pair, 2, base, 1);
                    }
                }
            }
            for (int j = 0; j < 3; ++j) {
                int u = house[p][j], where = a->pos[u][d];
                if (first(where) != slot[p][j]) continue;
                Branch *region[9];
                int count = 0;
                EACH (y, where) {
                    int r = cell[u][first(y)] * 9 + d;
                    region[count++] = w->branch + g->index[r];
                }
                compare_all(a, g, w, best, region, count, base, 6, dynamic ? NULL : effects, seen);
            }
        }
        compare_all(a, g, w, best, by_value, n, base, 5, dynamic ? NULL : effects, seen);
    }
    return best->hint->rating;
}
