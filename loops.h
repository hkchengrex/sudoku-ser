// SPDX-License-Identifier: MIT

// Unary chains used inside a dynamic chain. The ordinary search in chains.h
// can prune every path that cannot beat its current winner. Here a single
// assumption may enable several different eliminations. Keep all the proofs.
#pragma once

static int link_cause(const State *a, int q, int other, int strong) {
    int p = q / 9, r = other / 9;
    if (p == r) return CELL_LINK;
    for (int j = 0; j < 3; ++j) {
        int u = house[p][j];
        if (house[r][j] == u && (!strong || size(a->pos[u][q % 9]) == 2)) return BOX_LINK + j;
    }
    return ASSUME;
}

static void loop_hint(Receiver *dst, const Graph *g, const Paths *t, int src, int end, int last,
                      int mode) {
    // Nodes are stored backwards from the target, which closes the cycle.
    // A cycle has two views but only its forward path contributes to length.
    History *h = dst->history;
    begin_proof(h);
    uint8_t exclude[81] = {0};
    Mask reach[2][81] = {{0}};
    int r = src, w = last;
    for (;;) {
        h->path[h->count++] = r;
        h->path[h->count++] = NC + w;
        exclude[r / 9] = exclude[w / 9] = 1;
        for (int k = 0; k < 2; ++k) {
            const Links *v = &g->links[k ? w : r];
            for (int j = v->values; j < v->nw; ++j) {
                int q = v->weak[j];
                reach[k][q / 9] |= bit(q % 9);
            }
        }
        r = h->count == 2 ? end : t->parent[r];
        if (r == src) break;
        w = t->via[r];
    }
    Ids drops;
    drops.n = 0;
    for (int p = 0; p < 81; ++p)
        if (!exclude[p]) append_digits(&drops, p, reach[0][p] & reach[1][p]);
    if (!drops.n) return;
    const State *a = dst->state;
    for (int i = 0; i < h->count; i += 2) {
        int on = h->path[i], off = h->path[i + 1] - NC;
        dependency(dst, on, link_cause(a, on, off, 1));
    }
    h->n_path = h->count;
    h->path[h->n_path++] = LITERALS;
    h->path[h->n_path++] = NC + src;
    for (int i = h->count - 1; i > 0; --i) {
        int q = h->path[i];
        if (i & 1) {
            int on = q - NC;
            int from = i == h->count - 1 ? src : h->path[i + 1];
            dependency(dst, on, link_cause(a, on, from, 0));
            h->path[h->n_path++] = on;
        } else
            h->path[h->n_path++] = q + NC;
    }
    h->path[h->n_path++] = LITERALS;
    offer(dst, &drops, 0, mode == XY_CHAIN ? 7.0 : 6.5, mode);
}

// Reconstruct only successful paths. Each two-step edge remembers both
// the positive assertion and the elimination that implied it.
static void force_hint(Receiver *dst, const Paths *t, int src, int end, int positive, int mode) {
    History *h = dst->history;
    begin_proof(h);
    if (positive) h->path[h->n_path++] = NC + src;
    for (int q = end; q != NC; q = t->parent[q]) {
        h->path[h->n_path++] = q;
        if (positive && q == src) break;
        int off = t->via[q];
        dependency(dst, q, link_cause(dst->state, q, off, 1));
        h->path[h->n_path++] = NC + off;
    }
    h->count = h->n_path;
    h->path[h->n_path++] = LITERALS;
    offer_literal(dst, positive ? NC + src : src, mode == XY_CHAIN ? 7.0 : 6.6, mode);
}

static inline __attribute__((always_inline)) void inner_mode(Receiver *dst, const Graph *g,
                                                             Paths *t, int mode) {
    int use_x = mode != Y_CHAIN, use_y = mode != X_CHAIN;
    build_edges(g, t, mode, FULL);
    for (int i = 0; i < g->n; ++i) {
        int src = g->active[i], stamp = 2 * (mode * NC + i) + 1;
        const Links *v = &g->links[src];
        if (!v->values || (!use_x && !v->pair)) continue;
        if (t->begin[src] != t->end[src]) {
            if (use_x)
                for (int k = use_y ? 0 : v->values; k < v->nw; ++k) t->conflict[v->weak[k]] = stamp;
            t->seen[src] = stamp;
            t->queue[0] = src;
            int n = 1, force = NC;
            for (int j = 0; j < n; ++j) {
                int q = t->queue[j];
                if (use_x && force == NC && t->conflict[q] == stamp) force = q;
                for (int e = t->begin[q]; e < t->end[q]; ++e) {
                    int r = t->edge[e].on, w = t->edge[e].off;
                    if (t->seen[r] != stamp) {
                        t->seen[r] = stamp;
                        t->parent[r] = q;
                        t->via[r] = w;
                        t->queue[n++] = r;
                    } else if (r == src) {
                        // An off node that is already an ancestor can never
                        // lead to a new positive node. Check it only on closure.
                        int x = q;
                        while (x != src && t->via[x] != w) x = t->parent[x];
                        if (x == src) loop_hint(dst, g, t, src, q, w, mode);
                    }
                }
            }
            if (force != NC) force_hint(dst, t, src, force, 1, mode);
        }
        if (!use_x || !v->ns) continue;
        // Starting from a negative literal, only its strong neighbors
        // are reachable in one step. Stop at the first proof of the source.
        ++stamp;
        int n = 0;
        for (int j = use_y ? 0 : v->pair; j < v->ns; ++j) {
            int r = v->strong[j];
            if (t->seen[r] == stamp) continue;
            t->seen[r] = stamp;
            t->parent[r] = NC;
            t->via[r] = src;
            t->queue[n++] = r;
        }
        for (int j = 0; j < n; ++j) {
            int q = t->queue[j];
            for (int e = t->begin[q]; e < t->end[q]; ++e) {
                int r = t->edge[e].on;
                if (t->seen[r] == stamp) continue;
                t->seen[r] = stamp;
                t->parent[r] = q;
                t->via[r] = t->edge[e].off;
                if (r == src) {
                    force_hint(dst, t, src, src, 0, mode);
                    n = 0;
                    break;
                }
                t->queue[n++] = r;
            }
        }
    }
}

static void inner_unary(Receiver *dst, const Graph *g) {
    Paths t;
    memset(t.seen, 0, sizeof(t.seen));
    memset(t.conflict, 0, sizeof(t.conflict));
    inner_mode(dst, g, &t, X_CHAIN);
    inner_mode(dst, g, &t, Y_CHAIN);
    inner_mode(dst, g, &t, XY_CHAIN);
}
