// SPDX-License-Identifier: MIT

// Local deductions, in the reference solver's order. A "direct" hint only
// places the resulting single. Its supporting eliminations are explanatory.
#pragma once

// A set of two or more positions in a unit can fit on at most one
// box-line intersection. Look it up once for both locking techniques.
// Rank by intersection and then digit, as in the reference traversal.
static int locking(const State *a, Hint *h, int *ordinary) {
    int direct = NO_LOCK;
    *ordinary = NO_LOCK;
    for (int u = 0; u < 27; ++u)
        EACH (digits, a->dirty_digits) {
            int d = first(digits), i = line_of[u][a->pos[u][d]];
            int rank = 9 * i + d;
            if (rank >= direct) continue;
            const Intersection *l = &lines[i];
            if (!(a->pos[l->v][d] & ~l->to)) continue;
            if (rank < *ordinary) *ordinary = rank;
            for (int k = 0; k < 2; ++k) {
                int other = l->also[k];
                unsigned positions = a->pos[other][d], left = positions & ~l->other[k];
                if (left != positions && one(left)) {
                    h->place = code(cell[other][first(left)], d);
                    direct = rank;
                    break;
                }
            }
        }
    if (direct == NO_LOCK) return 0;
    return lines[direct / 9].u < 9 ? 17 : 19;
}

// Pairs, triples, quads and the dual operation on digit positions. Enumerate
// only combinations of entries with between two and k alternatives.
static int tuple(const State *a, Hint *h, int k, int hidden, int direct) {
    int min = direct ? k + 1 : 2 * k + hidden;
    for (int g = 0; g < 3; ++g)
        for (int u = scan[g]; u < scan[g] + 9; ++u) {
            if (k < 4 && !(a->dirty_units & bit(u))) continue;
            if (size(a->live[u]) < min) continue;
            unsigned eligible = 0;
            Mask m[9];
            for (int i = 0; i < 9; ++i) {
                m[i] = hidden ? a->pos[u][i] : a->c[cell[u][i]];
                int n = size(m[i]);
                if (n >= 2 && n <= k) eligible |= bit(i);
            }
            const Comb *sel = &sets[k][eligible];
            for (int z = 0; z < sel->n; ++z) {
                int chosen = sel->m[z], common = 0;
                EACH (x, chosen) common |= m[first(x)];
                if (size(common) != k) continue;
                if (direct) {
                    for (int d = 0; d < 9; ++d)
                        if (!(chosen & bit(d))) {
                            int left = m[d] & ~common;
                            if (left != m[d] && one(left)) {
                                h->place = code(cell[u][first(left)], d);
                                return 1;
                            }
                        }
                } else {
                    int where = hidden ? common : a->live[u] & ~chosen;
                    EACH (x, where) {
                        int p = cell[u][first(x)];
                        drop(h, p, a->c[p] & (hidden ? ~chosen : common));
                    }
                    if (h->n) return 1;
                }
            }
        }
    return 0;
}

static int fish(const State *a, Hint *h, int k) {
    for (int start = 18; start >= 9; start -= 9) {
        int best = 512;
        EACH (digits, k < 4 ? a->dirty_digits : FULL) {
            int d = first(digits);
            int eligible = 0, active = 0;
            for (int i = 0; i < 9; ++i) {
                int n = size(a->pos[start + i][d]);
                active += n > 0;
                if (n >= 2 && n <= k) eligible |= bit(i);
            }
            if (active < 2 * k) continue;
            const Comb *list = &sets[k][eligible];
            for (int z = 0; z < list->n && list->m[z] < best; ++z) {
                int chosen = list->m[z], common = 0;
                EACH (x, chosen) common |= a->pos[start + first(x)][d];
                if (size(common) != k) continue;
                int begin = h->n;
                EACH (x, FULL ^ chosen) {
                    int u = start + first(x);
                    EACH (y, a->pos[u][d] & common) h->rm[h->n++] = code(cell[u][first(y)], d);
                }
                if (h->n > begin) {
                    h->n -= begin;
                    memmove(h->rm, h->rm + begin, h->n * sizeof(int));
                    best = chosen;
                    break;
                }
            }
        }
        if (h->n) return 1;
    }
    return 0;
}

static int wings(const State *a, Hint *h, int xyz) {
    for (int p = 0; p < 81; ++p) {
        int center = a->c[p];
        if (size(center) != 2 + xyz) continue;
        int wing[20], n = 0;
        for (int j = 0; j < 20; ++j) {
            int q = peer[p][j];
            if (size(a->c[q]) == 2 && one(center & ~a->c[q])) wing[n++] = q;
        }
        for (int i = 0; i < n; ++i)
            for (int j = i + 1; j < n; ++j) {
                int q = wing[i], r = wing[j], common = a->c[q] & a->c[r];
                if (!one(common) || (!!(center & common)) != xyz ||
                    size(center | a->c[q] | a->c[r]) != 3)
                    continue;
                for (int z = 0; z < 20; ++z) {
                    int v = peer[q][z];
                    if (v != p && sees[v][r] && (!xyz || sees[v][p]) && (a->c[v] & common))
                        h->rm[h->n++] = code(v, first(common));
                }
                if (h->n) return 1;
            }
    }
    return 0;
}

static int basic(const State *a, Hint *h) {
    for (int alone = 1; alone >= 0; --alone)
        for (int g = 0; g < 3; ++g)
            for (int u = scan[g]; u < scan[g] + 9; ++u) {
                if (!a->singles[u] || one(a->live[u]) != alone) continue;
                int d = first(a->singles[u]);
                h->place = code(cell[u][first(a->pos[u][d])], d);
                return alone ? 10 : u < 9 ? 12 : 15;
            }
    int ordinary, r = locking(a, h, &ordinary);
    if (r) return r;
    if (tuple(a, h, 2, 1, 1)) return 20;
    for (int p = 0; p < 81; ++p)
        if (one(a->c[p])) {
            h->place = code(p, first(a->c[p]));
            return 23;
        }
    if (tuple(a, h, 3, 1, 1)) return 25;
    if (ordinary < NO_LOCK) {
        const Intersection *l = &lines[ordinary / 9];
        int d = ordinary % 9, v = l->v;
        EACH (x, a->pos[v][d] & ~l->to) h->rm[h->n++] = code(cell[v][first(x)], d);
        return l->u < 9 ? 26 : 28;
    }
    for (int k = 2; k <= 3; ++k) {
        if (tuple(a, h, k, 0, 0)) return 30 + 6 * (k - 2);
        if (fish(a, h, k)) return 32 + 6 * (k - 2);
        if (tuple(a, h, k, 1, 0)) return 34 + 6 * (k - 2);
    }
    if (wings(a, h, 0)) return 42;
    if (wings(a, h, 1)) return 44;
    return 0;
}
