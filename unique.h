// SPDX-License-Identifier: MIT

// Uniqueness rules assume the input has exactly one solution. Two cells
// in the same unit cannot both carry the same parity of an alternating loop.
#pragma once
typedef struct {
    const State *a;
    Hint *best;
    double score;
    int kind;
    int start, digits, d1, d2;
    int extra[18];
    uint8_t used[81];
} Loop;

static void record_loop(Loop *s, const Hint *h, double score, int kind) {
    if (!h->n || score > s->score || (score == s->score && kind >= s->kind)) return;
    s->score = score;
    s->kind = kind;
    s->best->n = h->n;
    memcpy(s->best->rm, h->rm, h->n * sizeof(int));
}

static void loop_sets(Loop *s, double base, int extra, int p, int q) {
    const State *a = s->a;
    int common = extra & a->c[p] & a->c[q];
    for (int k = size(extra); k <= 4; ++k) {
        for (int j = 0; j < 3; ++j) {
            int u = house[p][j];
            if (u != house[q][j] || 2 * k > size(a->live[u])) continue;
            int ip = bit(slot[p][j]), iq = bit(slot[q][j]);
            int rest = a->live[u] & ~(ip | iq);
            const Comb *choices = &sets[k - 1][rest];
            for (int i = 0; i < choices->n; ++i) {
                int chosen = choices->m[i], other = 0;
                EACH (x, chosen) other |= a->c[cell[u][first(x)]];
                if (size(common | other) != k || size(extra | other) != k) continue;
                Hint h;
                h.n = 0;
                EACH (x, rest ^ chosen) {
                    int r = cell[u][first(x)];
                    drop(&h, r, a->c[r] & (other | extra));
                }
                record_loop(s, &h, base + 0.1 * (k - 1), 3);
            }
            if (2 * k == size(a->live[u])) continue;
            int available = FULL & ~(s->digits | extra);
            choices = &sets[k - 2][available];
            for (int i = 0; i < (k == 2 ? 1 : choices->n); ++i) {
                int digits = s->digits | (k == 2 ? 0 : choices->m[i]), pos = 0;
                EACH (x, digits) {
                    int m = a->pos[u][first(x)] & ~iq;
                    if (!m) {
                        pos = 0;
                        break;
                    }
                    pos |= m;
                }
                if (size(pos) != k) continue;
                Hint h;
                h.n = 0;
                EACH (x, pos & rest) {
                    int r = cell[u][first(x)];
                    drop(&h, r, a->c[r] & ~digits);
                }
                // The hidden subset excludes both of the rescue cells.
                record_loop(s, &h, base + 0.1 * (k - 2), 3);
            }
        }
    }
}

static void check_loop(Loop *s, int len, int n) {
    if (!n) return;
    double base = 4.5;
    if (len >= 10) base += 0.3;
    if (len >= 8)
        base += 0.2;
    else if (len >= 6)
        base += 0.1;
    if (base > s->score) return;
    const State *a = s->a;
    int p = s->extra[0];
    Hint h;
    h.n = 0;
    if (n == 1) {
        drop(&h, p, s->digits);
        record_loop(s, &h, base, 1);
        return;
    }
    int q = s->extra[1], extra = (a->c[p] | a->c[q]) & ~s->digits;
    if (one(extra) || n > 2) {
        for (int i = 0; i < 20; ++i) {
            int r = peer[p][i];
            if (!(a->c[r] & extra)) continue;
            int k = 1;
            while (k < n && sees[r][s->extra[k]]) ++k;
            if (k == n) drop(&h, r, extra);
        }
        record_loop(s, &h, base, 2);
    } else {
        loop_sets(s, base, extra, p, q);
    }
    if (n != 2) return;
    int lock = 0;
    for (int i = 0; i < 3; ++i)
        if (house[p][i] == house[q][i]) {
            int u = house[p][i];
            if (size(a->pos[u][s->d1]) == 2) {
                lock = bit(s->d1);
                break;
            }
            if (size(a->pos[u][s->d2]) == 2) lock = bit(s->d2);
        }
    if (lock) {
        h.n = 0;
        drop(&h, p, s->digits ^ lock);
        drop(&h, q, s->digits ^ lock);
        record_loop(s, &h, base, 4);
    }
}

static inline int memberships(int p) {
    return bit(house[p][0]) | bit(house[p][1]) | bit(house[p][2]);
}
static void extend_loop(Loop *s, int p, int last, int len, int n, int seen_extra, int prev,
                        int next) {
    // Every house containing a loop member must have a member of
    // the other parity with the same pair. Prune dead ends immediately.
    for (int j = 0; j < 3; ++j) {
        int u = house[p][j];
        if (one(s->a->pos[u][s->d1] & s->a->pos[u][s->d2])) return;
    }
    s->used[p] = 1;
    for (int j = 0; j < 3; ++j)
        if (j != last) {
            int u = house[p][j];
            EACH (x, s->a->pos[u][s->d1] & s->a->pos[u][s->d2]) {
                int q = cell[u][first(x)];
                if (s->used[q]) {
                    if (q == s->start && len >= 4 && prev == next) check_loop(s, len, n);
                    continue;
                }
                // Explainer accumulates this union over siblings in the same call.
                int other = s->a->c[q] ^ s->digits;
                seen_extra |= other;
                if (other && n >= 2 && !one(seen_extra)) continue;
                int units = memberships(q);
                if (next & units) continue;
                if (other) s->extra[n] = q;
                extend_loop(s, q, j, len + 1, n + !!other, seen_extra, next | units, prev);
            }
        }
    s->used[p] = 0;
}

static int unique_loop(const State *a, Hint *h) {
    Loop s = {.a = a, .best = h, .score = 100.0};
    for (int p = 0; p < 81; ++p)
        if (size(a->c[p]) == 2) {
            s.start = p;
            s.digits = a->c[p];
            s.d1 = first(s.digits);
            s.d2 = first(s.digits ^ bit(s.d1));
            extend_loop(&s, p, -1, 1, 0, 0, memberships(p), 0);
            if (s.score == 4.5 && s.kind == 1) break;
        }
    if (h->n) h->exact = s.score;
    return h->n ? (int)(s.score * 10 + 0.5) : 0;
}

// Removing the potential "extras" must leave every unsolved cell and
// every unused unit-digit pair with exactly two alternatives.
static int bug(const State *a, Hint *h) {
    Mask multi[27] = {0}, extra[81] = {0};
    int need = 0;
    for (int p = 0; p < 81; ++p)
        if (size(a->c[p]) > 2) {
            ++need;
            for (int i = 0; i < 3; ++i) multi[house[p][i]] |= bit(slot[p][i]);
        }
    if (!need) return 0;
    int ids[81], n = 0, all = 0;
    for (int u = 0; u < 27; ++u)
        for (int d = 0; d < 9; ++d) {
            int m = a->pos[u][d];
            if (!m || size(m) == 2) continue;
            int suspect = m & multi[u];
            if (!suspect) return 0;
            if (one(suspect)) {
                int p = cell[u][first(suspect)];
                if (!extra[p]) ids[n++] = p;
                extra[p] |= bit(d);
                all |= bit(d);
            }
        }
    if (need != n) return 0;
    Mask left[27][9];
    memcpy(left, a->pos, sizeof(left));
    for (int i = 0; i < n; ++i) {
        int p = ids[i];
        if (size(a->c[p] ^ extra[p]) != 2) return 0;
        EACH (x, extra[p])
            for (int j = 0; j < 3; ++j) left[house[p][j]][first(x)] ^= bit(slot[p][j]);
    }
    for (int u = 0; u < 27; ++u)
        for (int d = 0; d < 9; ++d)
            if (left[u][d] && size(left[u][d]) != 2) return 0;
    int p = ids[0];
    if (n == 1) {
        drop(h, p, a->c[p] ^ all);
        return 56;
    }
    if (one(all)) {
        for (int i = 0; i < 20; ++i) {
            int r = peer[p][i], j = 1;
            if (!(a->c[r] & all)) continue;
            while (j < n && sees[ids[j]][r]) ++j;
            if (j == n) drop(h, r, all);
        }
        if (h->n) return 57;
    }
    if (n == 2 && sees[p][ids[1]]) {
        int q = ids[1], fixed = a->c[p] & a->c[q] & ~all;
        if (one(fixed)) {
            drop(h, p, a->c[p] & ~(extra[p] | fixed));
            drop(h, q, a->c[q] & ~(extra[q] | fixed));
            return 57;
        }
    }
    if (one(all)) return 0;
    for (int j = 0; j < 3; ++j) {
        int u = house[p][j], i = 1;
        while (i < n && house[ids[i]][j] == u) ++i;
        if (i != n) continue;
        int list[9], count = 0;
        for (i = 0; i < 20; ++i) {
            int r = peer[p][i];
            if (house[r][j] == u && !extra[r] && a->c[r]) list[count++] = r;
        }
        for (int k = 2; k <= 6 && k <= count; ++k) {
            for (int set = 1; set < bit(count); ++set)
                if (size(set) == k - 1) {
                    int m = 0;
                    EACH (x, set) m |= a->c[list[first(x)]];
                    if (size(m) != k || (all & ~m)) continue;
                    EACH (x, (bit(count) - 1) ^ set) {
                        int r = list[first(x)];
                        drop(h, r, m & a->c[r]);
                    }
                    if (h->n) return 57 + (k - 1);
                }
        }
    }
    return 0;
}

// In an aligned pair/triplet, an assignment may not exhaust the options
// of any cell seen by every member. Test all values of the last cell at once.

static inline int several(Cells x) { return (x & (x - 1)) != 0; }
static inline int low_cell(Cells x) {
    return (uint64_t)x ? __builtin_ctzll((uint64_t)x) : 64 + __builtin_ctzll((uint64_t)(x >> 64));
}

static int exclusion(const State *a, Hint *h, int p, int q, int r, Cells common) {
    // Put the longest list of candidates last for the parallel test.
    if (r >= 0 && size(a->c[p]) > size(a->c[r])) {
        int t = p;
        p = r;
        r = t;
    }
    if (r >= 0 && size(a->c[q]) > size(a->c[r])) {
        int t = q;
        q = r;
        r = t;
    }
    int both = sees[p][q], x = a->c[p], y = a->c[q];
    // conflicts[d] lists digits that cannot be combined with d because
    // they would use both values of a common bivalue neighbor.
    Mask conflicts[9] = {0}, triples[20];
    int n = 0;
    for (; common; common &= common - 1) {
        int m = a->c[low_cell(common)];
        if (size(m) == 2) {
            int d = first(m), e = first(m ^ bit(d));
            conflicts[d] |= bit(e);
            conflicts[e] |= bit(d);
        } else
            triples[n++] = m;
    }
    int dx = x, dy = y;
    if (r < 0) {
        EACH (i, x) {
            int d = first(i), ok = y & ~(conflicts[d] | (both ? bit(d) : 0));
            if (ok) {
                dx ^= bit(d);
                dy &= ~ok;
            }
        }
    } else {
        int z = a->c[r], dz = z;
        EACH (i, x) {
            int d = first(i), m = bit(d);
            int valid = z & ~(conflicts[d] | (sees[p][r] ? m : 0));
            if (!valid) continue;
            EACH (j, y & ~(conflicts[d] | (both ? m : 0))) {
                int e = first(j), mask = m | bit(e);
                int ok = valid & ~(conflicts[e] | (sees[q][r] ? bit(e) : 0));
                for (int t = 0; t < n && ok; ++t) {
                    int remaining = triples[t] & ~mask;
                    if (one(remaining)) ok &= ~remaining;
                }
                if (ok) {
                    dx &= ~m;
                    dy &= ~bit(e);
                    dz &= ~ok;
                    if (!(dx | dy | dz)) return 0;
                }
            }
        }
        drop(h, r, dz);
    }
    drop(h, p, dx);
    drop(h, q, dy);
    return h->n;
}

static int aligned(const State *a, Hint *h, int degree) {
    Cells excl[81], small = 0, heads = 0;
    for (int p = 0; p < 81; ++p)
        if (a->c[p] && size(a->c[p]) <= degree) small |= (Cells)1 << p;
    for (int p = 0; p < 81; ++p) {
        excl[p] = small & peers[p];
        if (a->c[p] && several(excl[p])) heads |= (Cells)1 << p;
    }
    // Two common excluders are necessary. Traversal is in increasing
    // combination mask order, then in peer order for the triplet tail.
    // If a possible tail or excluder changes, at least one of its
    // neighbors must be in the pair. Otherwise only revisit changed heads.
    Cells dirty = degree == 2 ? a->dirty_pair : a->dirty_triple;
    for (Cells high = heads; high; high &= high - 1) {
        int q = low_cell(high);
        Cells lower = heads & (((Cells)1 << q) - 1);
        if (!((dirty >> q) & 1)) lower &= dirty;
        for (; lower; lower &= lower - 1) {
            int p = low_cell(lower);
            Cells common = excl[p] & excl[q];
            if (!several(common)) continue;
            if (degree == 2) {
                if (exclusion(a, h, p, q, -1, common)) return 1;
                continue;
            }
            // A tail must see at least two of the pair's common excluders.
            // Find all such tails at once, then consider only the earliest
            // representation of each unordered triplet.
            Cells once = 0, twice = 0;
            for (Cells x = common; x; x &= x - 1) {
                Cells next = excl[low_cell(x)];
                twice |= once & next;
                once |= next;
            }
            Cells tails = (excl[p] | excl[q]) & twice;
            if (size(a->c[q]) <= 3) {
                tails &= ~((Cells)1 << q);
                Cells earlier = ((Cells)1 << q) - 1;
                tails &= ~(sees[p][q] ? earlier : earlier & excl[q]);
            }
            if (size(a->c[p]) <= 3) {
                tails &= ~((Cells)1 << p);
                Cells earlier = ((Cells)1 << p) - 1;
                tails &= ~(sees[p][q] ? earlier : earlier & excl[p]);
            }
            for (Cells x = tails; x; x &= x - 1) {
                int r = low_cell(x);
                if (!exclusion(a, h, p, q, r, common & excl[r])) continue;
                // Multiple hits are rare. Recheck only the preceding candidates
                // in peer order if this triple would actually remove a value.
                for (int k = 0; k < 40; ++k) {
                    int v = peer[k < 20 ? p : q][k % 20];
                    if (v == r) return 1;
                    if ((tails >> v) & 1) {
                        Hint alt;
                        alt.n = 0;
                        if (exclusion(a, &alt, p, q, v, common & excl[v])) {
                            h->n = alt.n;
                            memcpy(h->rm, alt.rm, h->n * sizeof(int));
                            return 1;
                        }
                    }
                }
                return 1;
            }
        }
    }
    return 0;
}
