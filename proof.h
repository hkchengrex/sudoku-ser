// SPDX-License-Identifier: MIT

// Proofs for advanced forcing chains. The common, non-nested solver only
// needs a length and one best conclusion. A nested solver needs all useful
// conclusions, the original assumptions that made them possible, and the
// identity of each subproof so its cost is charged only once.
#pragma once

// An assertion in [0, NC) places a candidate. Adding NC excludes it.
enum {
    LITERALS = 2 * NC,
    NO_REASON = 0,
    ASSUME,
    CELL_LINK,
    BOX_LINK,
    ROW_LINK,
    COLUMN_LINK,
    ADVANCED
};
enum { PATH_SPACE = 9 * (LITERALS + 1) };

typedef struct {
    double rating;
    int cost, key, serial;
    int drops, parents, path;
    unsigned refs;
    // Eliminations, dependencies in the enclosing branch, and the ordered
    // assertions of the proof, separated by LITERALS between targets.
    uint16_t data[];
} Inference;

typedef struct {
    uint16_t cause, parent;
} Reason;
typedef struct {
    Reason why[LITERALS];
    uint16_t order[LITERALS];
    int n_on, n_off, conflict;
    Inference *extra[NC];
} Proof;

typedef struct {
    int n;
    uint16_t ids[NC];
} Ids;

// Collect the breadth-first order of the ancestors of each target.
// The paths also distinguish genuinely different proofs of the same result.
typedef struct {
    int count, cost, n_path, n_nested;
    uint16_t path[PATH_SPACE];
    Inference *nested[PATH_SPACE];
    Ids required;
    uint8_t has[NC];
} History;

typedef struct {
    const State *state;
    const State *outer; // non-null when solving inside an assumption
    Best *best;         // only for the outermost call
    Inference **items;
    int n, capacity, serial, error;
    History *history;
} Receiver;

// A single subproof can remove several candidates. Its originating
// search releases its reference before the enclosing proof is consumed.
static void release_inference(Inference *m) {
    if (!--m->refs) free(m);
}

static void release_proof(Proof *p) {
    if (p->conflict) p->why[p->conflict - 1].cause = NO_REASON;
    for (int i = 0; i < p->n_on; ++i) p->why[p->order[i]].cause = NO_REASON;
    for (int i = 0; i < p->n_off; ++i) {
        int q = p->order[NC + i] - NC;
        p->why[NC + q].cause = NO_REASON;
        if (p->extra[q]) {
            release_inference(p->extra[q]);
            p->extra[q] = NULL;
        }
    }
    p->n_on = p->n_off = p->conflict = 0;
}

static void release_hints(Receiver *dst) {
    for (int i = 0; i < dst->n; ++i) release_inference(dst->items[i]);
    free(dst->items);
}

static void append_digits(Ids *list, int p, int mask) {
    EACH (x, mask) list->ids[list->n++] = 9 * p + first(x);
}
static void append_positions(Ids *list, int u, int d, int mask) {
    EACH (x, mask) list->ids[list->n++] = 9 * cell[u][first(x)] + d;
}

static void begin_proof(History *h) {
    h->count = h->cost = h->n_path = h->n_nested = h->required.n = 0;
    memset(h->has, 0, sizeof(h->has));
}

static void require_off(History *h, int id) {
    if (!h->has[id]) {
        h->has[id] = 1;
        h->required.ids[h->required.n++] = id;
    }
}

// A newly available single depends on the candidates removed from that
// cell or house since the enclosing assumption was made.
static void dependency(Receiver *dst, int lit, int cause) {
    if (!dst->outer || lit >= NC) return;
    const State *src = dst->outer, *cur = dst->state;
    History *h = dst->history;
    int p = lit / 9, d = lit % 9;
    if (cause == CELL_LINK) {
        EACH (v, src->c[p] & ~cur->c[p]) require_off(h, 9 * p + first(v));
    } else if (cause >= BOX_LINK && cause <= COLUMN_LINK) {
        int u = house[p][cause - BOX_LINK];
        EACH (x, src->pos[u][d] & ~cur->pos[u][d]) require_off(h, 9 * cell[u][first(x)] + d);
    }
}

static void charge_inner(History *h, Inference *note) {
    if (!note->path) return;
    const uint16_t *path = note->data + note->drops + note->parents;
    for (int i = 0; i < h->n_nested; ++i) {
        const Inference *other = h->nested[i];
        if (other == note ||
            (other->path == note->path && !memcmp(other->data + other->drops + other->parents, path,
                                                  note->path * sizeof(*path))))
            return;
    }
    h->nested[h->n_nested++] = note;
    h->cost += note->cost;
}

static inline void visit(uint16_t *queue, int *n, uint8_t *seen, int x) {
    if (!seen[x]) {
        seen[x] = 1;
        queue[(*n)++] = x;
    }
}

// Strong links in a dynamic chain become available only after every
// alternative has been removed. The triggering elimination is the first
// parent. The others follow in digit or position order.
static void collect_target(Receiver *dst, const Proof *branch, int target, int root_cause) {
    uint8_t seen[LITERALS] = {0};
    uint16_t queue[LITERALS];
    int n = 0;
    History *h = dst->history;
    const State *initial = dst->state;
    visit(queue, &n, seen, target);
    for (int i = 0; i < n; ++i) {
        int x = queue[i];
        const Reason *r = &branch->why[x];
        if (dst->outer) {
            h->path[h->n_path++] = x;
            dependency(dst, x, r->cause == ASSUME ? root_cause : r->cause);
        }
        if (r->cause == ASSUME) continue;
        if (r->cause == ADVANCED) {
            const int q = x - NC;
            Inference *note = branch->extra[q];
            charge_inner(h, note);
            for (int j = 0; j < note->parents; ++j)
                visit(queue, &n, seen, NC + note->data[note->drops + j]);
            continue;
        }
        visit(queue, &n, seen, r->parent);
        if (x >= NC) continue;
        int p = x / 9, d = x % 9;
        if (r->cause == CELL_LINK) {
            EACH (v, initial->c[p] ^ bit(d)) visit(queue, &n, seen, NC + 9 * p + first(v));
        } else {
            int k = r->cause - BOX_LINK, u = house[p][k];
            EACH (t, initial->pos[u][d] ^ bit(slot[p][k]))
                visit(queue, &n, seen, NC + 9 * cell[u][first(t)] + d);
        }
    }
    h->count += n;
    if (dst->outer) h->path[h->n_path++] = LITERALS;
}

static int compare_inference(const void *left, const void *right) {
    const Inference *a = *(Inference *const *)left, *b = *(Inference *const *)right;
    if (a->rating != b->rating) return a->rating < b->rating ? -1 : 1;
    if (a->cost != b->cost) return a->cost - b->cost;
    if (a->key != b->key) return a->key - b->key;
    return a->serial - b->serial;
}

static Inference *make_inference(const Ids *drops, const Ids *parents, const History *h) {
    int path = h ? h->n_path : 0;
    size_t bytes = (drops->n + parents->n + path) * sizeof(uint16_t);
    Inference *m = malloc(sizeof(*m) + bytes);
    if (!m) return NULL;
    m->refs = 1;
    m->drops = drops->n;
    m->parents = parents->n;
    m->path = path;
    m->cost = h ? h->cost + h->count : 0;
    memcpy(m->data, drops->ids, m->drops * sizeof(uint16_t));
    memcpy(m->data + m->drops, parents->ids, m->parents * sizeof(uint16_t));
    if (h) memcpy(m->data + m->drops + m->parents, h->path, path * sizeof(uint16_t));
    return m;
}

// Equivalent eliminations keep their highest priority proof, even if it
// turns out to have no dependency on the assumption. This ordering matters.
static void offer(Receiver *dst, const Ids *drops, int place, double base, int key) {
    if (!drops->n || dst->error) return;
    History *h = dst->history;
    int cost = h->count + h->cost;
    double rating = difficulty(base, cost);
    if (!dst->outer) {
        if (!better(dst->best, rating, cost, key)) return;
        Hint *hint = dst->best->hint;
        hint->place = place;
        hint->n = drops->n;
        for (int i = 0; i < drops->n; ++i) hint->rm[i] = drops->ids[i] + 1;
        save_rank(dst->best, rating, cost, key);
        return;
    }
    int i;
    for (i = 0; i < dst->n; ++i) {
        Inference *old = dst->items[i];
        if (old->drops == drops->n && !memcmp(old->data, drops->ids, drops->n * sizeof(uint16_t))) {
            if (rating > old->rating ||
                (rating == old->rating &&
                 (cost > old->cost || (cost == old->cost && key >= old->key))))
                return;
            break;
        }
    }
    if (i == dst->capacity) {
        int capacity = dst->capacity ? dst->capacity * 2 : 16;
        Inference **items = realloc(dst->items, capacity * sizeof(*items));
        if (!items) {
            dst->error = SER_NOMEM;
            return;
        }
        dst->items = items;
        dst->capacity = capacity;
    }
    Inference *m = make_inference(drops, &h->required, h);
    if (!m) {
        dst->error = SER_NOMEM;
        return;
    }
    m->rating = rating;
    m->key = key;
    m->serial = dst->serial++;
    if (i < dst->n)
        release_inference(dst->items[i]);
    else
        ++dst->n;
    dst->items[i] = m;
}

static void offer_literal(Receiver *dst, int lit, double base, int key) {
    Ids drop_list = {.n = 0};
    if (lit >= NC)
        drop_list.ids[drop_list.n++] = lit - NC;
    else
        append_digits(&drop_list, lit / 9, dst->state->c[lit / 9] & ~bit(lit % 9));
    offer(dst, &drop_list, lit >= NC ? 0 : lit + 1, base, key);
}
