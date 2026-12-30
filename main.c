// SPDX-License-Identifier: MIT

// C implementation of the serate command for classic 9x9 Sudoku.
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "serate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <windows.h>
#else
#include <sys/stat.h>
#endif

typedef struct {
    const char *input, *output, *format;
    int mode;
    unsigned long long ordinal;
} Options;

static void help(int html) {
    if (html) fputs("<!doctype html><html lang=\"en\"><title>serate</title><body><pre>\n", stderr);
    fputs("serate  |  Native Sudoku Explainer ratings (" SER_RULES_VERSION ")\n"
          "\n"
          "serate [options] [puzzle ...]\n"
          "\n"
          "Use one puzzle per line. The first 81 characters give the board,\n"
          "in row order. Enter 1 to 9 for a clue and . or 0 for a blank.\n"
          "Short lines are skipped. Standard input is used without operands.\n"
          "\n"
          "  -i, --input=FILE   Read from FILE or - for standard input\n"
          "  -o, --output=FILE  Write to FILE or - for standard output\n"
          "  -f, --format=TEXT  Output format (default %r/%p/%d)\n"
          "  -p, --pearl        Stop if a later rating exceeds the pearl\n"
          "  -d, --diamond      Also stop if the pearl exceeds the diamond\n"
          "  -m, --man          Show this manual\n"
          "  -h, --html         Show this manual in HTML\n"
          "  -V, --version      Print the reference rules version\n"
          "\n"
          "  %r  Maximum difficulty over all steps\n"
          "  %p  Maximum through the first placement\n"
          "  %d  Difficulty of the first step\n"
          "  %g  Original input line including any suffix\n"
          "  %n  Puzzle number, starting at 1\n"
          "  %e  Elapsed time\n"
          "  %%  A percent sign\n"
          "\n"
          "20.0 means unsolved, ambiguous, or rejected by a filter.\n"
          "0.0 means no deductions, an invalid board, or a processing error.\n"
          "\n"
          "sudoku-ser is distributed under the MIT license.\n",
          stderr);
    if (html) fputs("</pre></body></html>\n", stderr);
}

static char option(const char *arg, const char **value) {
    if (arg[1] != '-') {
        if (arg[2]) *value = arg + 2;
        return arg[1];
    }
    static const struct {
        const char *name;
        char flag;
    } names[] = {{"diamond", 'd'}, {"pearl", 'p'}, {"format", 'f'}, {"in", 'i'},
                 {"input", 'i'},   {"out", 'o'},   {"output", 'o'}, {"man", 'm'},
                 {"help", 'm'},    {"html", 'h'},  {"version", 'V'}};
    const char *name = arg + 2;
    size_t n = strcspn(name, "=");
    if (name[n]) *value = name + n + 1;
    for (size_t j = 0; j < sizeof(names) / sizeof(names[0]); ++j)
        if (strlen(names[j].name) == n && !strncmp(names[j].name, name, n)) return names[j].flag;
    return '?';
}

static long long milliseconds(void) {
    struct timespec t;
    if (timespec_get(&t, TIME_UTC) != TIME_UTC) return 0;
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void elapsed(FILE *stream, long long ms) {
    long long s = ms / 1000;
    if (s < 60)
        fprintf(stream, "%lld.%02llds", s, ms / 10 % 100);
    else if (s < 3600)
        fprintf(stream, "%lldm%02llds", s / 60, s % 60);
    else if (s < 86400)
        fprintf(stream, "%lldh%02lldm", s / 3600, s / 60 % 60);
    else
        fprintf(stream, "%lldd%02lldh", s / 86400, s / 3600 % 24);
}

static void number(FILE *stream, int n) { fprintf(stream, "%d.%d", n / 10, n % 10); }

static int process(FILE *out, Options *opts, const char *line) {
    if (strlen(line) < 81) return 0;
    ++opts->ordinal;
    uint8_t p[81];
    for (int j = 0; j < 81; ++j) p[j] = (line[j] >= '1' && line[j] <= '9') ? line[j] - '0' : 0;
    long long t = milliseconds();
    SerRating rating = {0};
    int result = ser_score(p, opts->mode, &rating);
    long long ms = milliseconds() - t;
    int status = 0;
    if (result == SER_AMBIGUOUS)
        rating.rating = SER_UNSOLVED;
    else if (result < 0) {
        rating = (SerRating){0};
        fprintf(stderr, "serate: puzzle %llu %s (%d)\n", opts->ordinal,
                result == SER_INVALID ? "is invalid" : "could not be rated", result);
        status = 1;
    }
    for (const char *f = opts->format; *f; ++f) {
        if (*f != '%' || !f[1]) {
            fputc(*f, out);
            continue;
        }
        switch (*++f) {
        case 'r':
            number(out, rating.rating);
            break;
        case 'p':
            number(out, rating.pearl);
            break;
        case 'd':
            number(out, rating.diamond);
            break;
        case 'g':
            fputs(line, out);
            break;
        case 'n':
            fprintf(out, "%llu", opts->ordinal);
            break;
        case 'e':
            elapsed(out, ms > 0 ? ms : 0);
            break;
        default:
            fputc('%', out);
            break;
        }
    }
    fputc('\n', out);
    if (fflush(out) || ferror(out)) return -1;
    return status;
}

// Retain the complete input line for %g. Do not impose a limit on metadata.
static int read_line(FILE *in, char **buffer, size_t *capacity) {
    size_t n = 0;
    int c;
    while ((c = fgetc(in)) != EOF && c != '\n' && c != '\r') {
        if (n + 1 >= *capacity) {
            if (*capacity > SIZE_MAX / 2) return -1;
            size_t cap = *capacity ? 2 * (*capacity) : 256;
            char *line = realloc(*buffer, cap);
            if (!line) return -1;
            *buffer = line;
            *capacity = cap;
        }
        (*buffer)[n++] = (char)c;
    }
    if (ferror(in)) return -1;
    if (!n && c == EOF) return 0;
    if (n)
        (*buffer)[n] = '\0';
    else if (*buffer)
        (*buffer)[0] = '\0';
    return 1;
}

// Check the file itself before opening an output path for truncation.
// Different spellings, hard links and redirected standard input can alias it.
static int same_file(FILE *input, const char *output) {
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION a, b;
    HANDLE source = (HANDLE)_get_osfhandle(_fileno(input));
    if (!GetFileInformationByHandle(source, &a)) return 0;
    HANDLE target = CreateFileA(output, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (target == INVALID_HANDLE_VALUE) return 0;
    int ok = GetFileInformationByHandle(target, &b);
    CloseHandle(target);
    return ok && a.dwVolumeSerialNumber == b.dwVolumeSerialNumber &&
           a.nFileIndexHigh == b.nFileIndexHigh && a.nFileIndexLow == b.nFileIndexLow;
#else
    struct stat a, b;
    return !fstat(fileno(input), &a) && S_ISREG(a.st_mode) && !stat(output, &b) &&
           a.st_dev == b.st_dev && a.st_ino == b.st_ino;
#endif
}

int main(int argc, char **argv) {
    Options opts = {.output = "-", .format = "%r/%p/%d"};
    int i = 1;
    while (i < argc && argv[i][0] == '-' && argv[i][1]) {
        const char *arg = argv[i++], *value = NULL;
        if (!strcmp(arg, "--")) break;
        char flag = option(arg, &value);
        if (flag == 'i' || flag == 'o' || flag == 'f') {
            if (!value && i < argc) value = argv[i++];
            if (!value) {
                fprintf(stderr, "serate: missing argument for %s\n", arg);
                return 2;
            }
        } else if (value)
            flag = '?';
        switch (flag) {
        case 'd':
        case 'p':
            opts.mode = flag;
            break;
        case 'f':
            opts.format = value;
            break;
        case 'i':
            opts.input = value;
            break;
        case 'o':
            opts.output = value;
            break;
        case 'm':
        case 'h':
            help(flag == 'h');
            return 0;
        case 'V':
            puts(SER_RULES_VERSION);
            return 0;
        default:
            fprintf(stderr, "serate: unknown option %s (see --man)\n", arg);
            return 2;
        }
    }
    if (!opts.input && i == argc) opts.input = "-";
    FILE *in = NULL, *out = stdout;
    if (opts.input) {
        in = !strcmp(opts.input, "-") ? stdin : fopen(opts.input, "r");
        if (!in) {
            perror(opts.input);
            return 2;
        }
    }
    if (strcmp(opts.output, "-")) {
        if (in && (!strcmp(opts.input, opts.output) || same_file(in, opts.output))) {
            fputs("serate: choose different input and output files\n", stderr);
            if (in && in != stdin) fclose(in);
            return 2;
        }
        out = fopen(opts.output, "w");
        if (!out) {
            perror(opts.output);
            if (in && in != stdin) fclose(in);
            return 2;
        }
    }
    int status = 0;
    char *line = NULL;
    size_t capacity = 0;
    for (;;) {
        const char *p;
        if (in) {
            int r = read_line(in, &line, &capacity);
            if (!r) break;
            if (r < 0) {
                fputs("serate: cannot read input\n", stderr);
                status = 2;
                break;
            }
            if (!line) continue;
            p = line;
        } else {
            if (i == argc) break;
            p = argv[i++];
        }
        int r = process(out, &opts, p);
        if (r < 0) {
            fputs("serate: cannot write output\n", stderr);
            status = 2;
            break;
        }
        if (r) status = 1;
    }
    free(line);
    if (in && in != stdin && fclose(in)) status = 2;
    if (out != stdout && fclose(out)) status = 2;
    return status;
}
