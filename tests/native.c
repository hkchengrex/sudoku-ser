// SPDX-License-Identifier: MIT
// Include the implementation here so the two deepest stages can be exercised
// directly, even when a less expensive rule would normally win first.
#include "../serate.c"
#include <stdio.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "check failed at %s:%d: %s\n", __FILE__, __LINE__, #condition);        \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static void parse(const char *s, uint8_t *p) {
    CHECK(strlen(s) == 81);
    for (int i = 0; i < 81; ++i) {
        CHECK(s[i] >= '0' && s[i] <= '9');
        p[i] = s[i] - '0';
    }
}

static void check_api(void) {
    uint8_t boards[4][81] = {{0}};
    int scores[4];
    SerRating r;
    parse("247819356361254798895673124482795631953168247176432985514327869728946513639581472",
          boards[0]);
    memcpy(boards[1], boards[0], 81);
    boards[1][80] = 0;
    boards[2][0] = boards[2][1] = 1;
    ser_rate(boards[0], 4, scores);
    CHECK(scores[0] == 0 && scores[1] == 10);
    CHECK(scores[2] == SER_INVALID && scores[3] == SER_AMBIGUOUS);
    ser_rate_unique(boards[0], 2, scores);
    CHECK(scores[0] == 0 && scores[1] == 10);
    int buf[6] = {-1, -1, -1, -1, -1, -1};
    CHECK(ser_trace(boards[1], buf, 5) == SER_BUFFER && buf[5] == -1);
    CHECK(ser_trace(boards[1], buf, 6) == 10 && buf[0] == 10 && buf[1] == 722 && !buf[5]);
    CHECK(ser_trace(boards[0], buf, 6) == 0 && !buf[0]);
    CHECK(ser_trace(boards[1], NULL, 0) == SER_BUFFER);
    boards[2][1] = 10;
    CHECK(ser_score(boards[2], SER_FULL, &r) == SER_INVALID);
    CHECK(ser_score(boards[1], -5, &r) == SER_INVALID);
    CHECK(ser_score(NULL, SER_FULL, &r) == SER_INVALID);

    parse("000008300040070000000200701007053008900001050000900600026040500000000000108005002",
          boards[0]);
    CHECK(ser_score(boards[0], SER_FULL, &r) == 84 && r.pearl == 84 && r.diamond == 26);
    CHECK(ser_score(boards[0], SER_PEARL, &r) == 84 && r.pearl == 84 && r.diamond == 26);
    CHECK(ser_score(boards[0], SER_DIAMOND, &r) == 200 && r.pearl == 0 && r.diamond == 26);
}

static int compare_ints(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

static int read_int(FILE *f) {
    int value;
    CHECK(fscanf(f, "%d", &value) == 1);
    return value;
}

static void expect(FILE *f, int actual, int index, const char *field) {
    int wanted = read_int(f);
    if (actual != wanted) {
        fprintf(stderr, "step %d, %s: got %d, expected %d\n", index, field, actual, wanted);
        exit(1);
    }
}

// A row starts with the puzzle and the number of deductions. Each deduction
// stores rating, placement, chain complexity, sort key, count and sorted IDs.
static void check_paths(void) {
    FILE *f = fopen("tests/paths.txt", "r");
    CHECK(f != NULL);
    int traces = 0, total = 0;
    char line[82];
    while (fscanf(f, "%81s", line) == 1) {
        ++traces;
        uint8_t p[81];
        parse(line, p);
        int buf[SER_TRACE_CAPACITY], *v = buf;
        int result = ser_trace(p, buf, SER_TRACE_CAPACITY);
        CHECK(result > 0 && result < SER_UNSOLVED);
        int batch_score;
        ser_rate_unique(p, 1, &batch_score);
        CHECK(batch_score == result);
        int count = read_int(f);
        for (int i = 1; i <= count; ++i) {
            expect(f, v[0], i, "rating");
            expect(f, v[1], i, "placement");
            expect(f, v[2], i, "complexity");
            expect(f, v[3], i, "sort key");
            expect(f, v[4], i, "elimination count");
            qsort(v + 5, v[4], sizeof(*v), compare_ints);
            for (int j = 0; j < v[4]; ++j) expect(f, v[5 + j], i, "elimination");
            v += 5 + v[4];
        }
        CHECK(*v == 0);
        total += count;
    }
    CHECK(feof(f) && traces == 5);
    fclose(f);
    printf("Matched %d steps on %d puzzles\n", total, traces);
}

// Collect every distinct deduction in priority order, including proofs that
// would normally be discarded as soon as a cheaper technique succeeds.
static void check_stage(int level, const char *path) {
    FILE *f = fopen(path, "r");
    CHECK(f != NULL);
    char line[82];
    CHECK(fscanf(f, "%81s", line) == 1);
    uint8_t p[81];
    parse(line, p);
    State a;
    CHECK(read_board(&a, p));
    Graph g;
    build_graph(&a, &g);
    ProofStorage w = {.history = malloc(sizeof(History))};
    CHECK(w.history != NULL);
    Receiver dst = {.state = &a, .outer = &a, .history = w.history};
    CHECK(!search_detailed(&dst, &g, 1, level, &w));
    expect(f, dst.n, 0, "hint count");
    CHECK(dst.n > 0);
    qsort(dst.items, dst.n, sizeof(*dst.items), compare_inference);
    for (int i = 0; i < dst.n; ++i) {
        const Inference *m = dst.items[i];
        expect(f, (int)(m->rating * 10 + 0.5), i + 1, "rating");
        expect(f, m->cost, i + 1, "complexity");
        expect(f, m->key, i + 1, "sort key");
        expect(f, m->drops, i + 1, "elimination count");
        for (int j = 0; j < m->drops; ++j) expect(f, m->data[j] + 1, i + 1, "elimination");
    }
    CHECK(fscanf(f, "%81s", line) == EOF);
    fclose(f);
    printf("Matched all %d stage %d deductions\n", dst.n, level);
    release_hints(&dst);
    release_storage(&w);
}

int main(void) {
    check_api();
    check_paths();
    check_stage(4, "tests/dynamic.txt");
    check_stage(5, "tests/nested.txt");
    return 0;
}
