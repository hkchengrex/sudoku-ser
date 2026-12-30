// SPDX-License-Identifier: MIT

// Local deductions on the grid *inside* a dynamic chain. At each stall
// collect every elimination of the first productive rule. Each one must
// depend on at least one removal made in this branch.
#pragma once

static void enqueue(Proof *p, int lit, int cause, int parent) {
    p->why[lit] = (Reason){cause, parent};
    if (lit < NC)
        p->order[p->n_on++] = lit;
    else
        p->order[NC + p->n_off++] = lit;
}

static void queue_inference(Proof *p, Inference *note) {
    if (!note->parents) return;
    for (int i = 0; i < note->drops; ++i) {
        int q = note->data[i];
        if (p->why[NC + q].cause) continue;
        ++note->refs;
        p->extra[q] = note;
        enqueue(p, NC + q, ADVANCED, 0);
    }
}

static int queue_effects(Proof *p, const Ids *removals, const Ids *deps) {
    if (!deps->n || !removals->n) return 0;
    // Rules already visit candidates in cell and digit order. Enqueue
    // them directly so proofs do not depend on hash-table iteration.
    Inference *note = make_inference(removals, deps, NULL);
    if (!note) return SER_NOMEM;
    queue_inference(p, note);
    release_inference(note);
    return 0;
}

static int inner_lock(const State *start, const State *a, Proof *branch) {
    // Each house-digit pair can point into at most one other house.
    // Keep the reference order when several intersections become live together.
    Mask digits[LINE_COUNT] = {0};
    Cells hits = 0;
    for (int u = 0; u < 27; ++u)
        for (int d = 0; d < 9; ++d) {
            int i = line_of[u][a->pos[u][d]];
            if (i >= LINE_COUNT || !(start->pos[u][d] & ~lines[i].from)) continue;
            digits[i] |= bit(d);
            hits |= (Cells)1 << i;
        }
    for (; hits; hits &= hits - 1) {
        int i = low_cell(hits);
        const Intersection *l = &lines[i];
        EACH (x, digits[i]) {
            int d = first(x), to = a->pos[l->v][d] & ~l->to;
            if (!to) continue;
            Ids deps, removals;
            deps.n = removals.n = 0;
            append_positions(&deps, l->u, d, start->pos[l->u][d] & ~l->from);
            append_positions(&removals, l->v, d, to);
            if (queue_effects(branch, &removals, &deps)) return SER_NOMEM;
        }
    }
    return 0;
}

static int inner_pairs(const State *start, const State *a, Proof *branch, int hidden) {
    for (int g = 0; g < 3; ++g)
        for (int u = scan[g]; u < scan[g] + 9; ++u) {
            if (size(a->live[u]) < 4 + hidden) continue;
            int eligible = 0;
            Mask m[9];
            for (int j = 0; j < 9; ++j) {
                m[j] = hidden ? a->pos[u][j] : a->c[cell[u][j]];
                if (size(m[j]) == 2) eligible |= bit(j);
            }
            const Comb *pairs = &sets[2][eligible];
            for (int z = 0; z < pairs->n; ++z) {
                int ij = pairs->m[z], i = first(ij), j = first(ij ^ bit(i));
                if (m[i] != m[j]) continue;
                int pair = m[i];
                Ids deps, removals;
                deps.n = removals.n = 0;
                if (hidden) {
                    EACH (x, FULL ^ pair) {
                        int p = cell[u][first(x)];
                        append_digits(&deps, p, start->c[p] & ij);
                    }
                    EACH (x, pair) {
                        int p = cell[u][first(x)];
                        append_digits(&removals, p, a->c[p] & ~ij);
                    }
                } else {
                    EACH (x, ij) {
                        int p = cell[u][first(x)];
                        append_digits(&deps, p, start->c[p] & ~pair);
                    }
                    EACH (x, FULL ^ ij) {
                        int p = cell[u][first(x)];
                        append_digits(&removals, p, a->c[p] & pair);
                    }
                }
                if (queue_effects(branch, &removals, &deps)) return SER_NOMEM;
            }
        }
    return 0;
}

static int inner_fish(const State *start, const State *a, Proof *branch) {
    for (int base = 18; base >= 9; base -= 9) {
        int eligible = 0;
        Mask digits[9] = {0};
        for (int d = 0; d < 9; ++d) {
            int live = 0;
            for (int i = 0; i < 9; ++i) live += start->pos[base + i][d] != 0;
            if (live < 4) continue;
            for (int i = 0; i < 9; ++i)
                if (size(a->pos[base + i][d]) == 2) {
                    eligible |= bit(i);
                    digits[i] |= bit(d);
                }
        }
        const Comb *pairs = &sets[2][eligible];
        for (int z = 0; z < pairs->n; ++z) {
            int ij = pairs->m[z], i = first(ij), j = first(ij ^ bit(i));
            EACH (v, digits[i] & digits[j]) {
                int d = first(v), cross = a->pos[base + i][d];
                if (cross != a->pos[base + j][d]) continue;
                Ids deps, removals;
                deps.n = removals.n = 0;
                EACH (x, ij) {
                    int u = base + first(x);
                    append_positions(&deps, u, d, start->pos[u][d] & ~cross);
                }
                // Visit the affected rows first for either X-Wing orientation.
                int rows = base == 18 ? cross : FULL ^ ij, cols = base == 18 ? FULL ^ ij : cross;
                EACH (x, rows) {
                    int u = 9 + first(x);
                    append_positions(&removals, u, d, a->pos[u][d] & cols);
                }
                if (queue_effects(branch, &removals, &deps)) return SER_NOMEM;
            }
        }
    }
    return 0;
}
