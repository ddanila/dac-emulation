#include "ural1.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool load(struct ural1 *m, FILE *image)
{
    char line[128], tail;
    unsigned entry, addr, word;
    bool seen[2048] = {false};
    if (!fgets(line, sizeof line, image) ||
        strncmp(line, "entry ", 6) || strspn(line+6, "01234567") != 4 ||
        sscanf(line, "entry %4o %c", &entry, &tail) != 1 || entry > 03777)
        return false;
    while (fgets(line, sizeof line, image)) {
        if (strspn(line, "01234567") != 4 || line[4] != ' ' ||
            strspn(line+5, "01234567") != 6 ||
            sscanf(line, "%4o %6o %c", &addr, &word, &tail) != 2 ||
            addr > 03777 || seen[addr])
            return false;
        seen[addr] = true;
        m->drum[addr] = word;
    }
    ural1_fetch(m, entry);
    return !ferror(image);
}

static const char *const reason[] = {"none", "halt", "overflow", "unsupported",
        "paused", "address", "interlock", "protected", "media-error"};

static const char *const idle[] = {"none", "skip", "retry"};

static void report(const struct ural1 *m, struct ural1_event e)
{
    printf("{\"pc\":%u,\"command\":%" PRIu32 ",\"s\":%" PRIu64 ",\"r\":%" PRIu64
           ",\"extra\":%u,\"omega\":%d,\"phi\":%d,\"f\":%u,\"done\":%d,"
           "\"stop\":\"%s\",\"writes\":[",
           m->pc, m->command, m->s, m->r, m->extra, m->omega, m->phi, m->f,
           e.done, reason[m->stop]);
    for (unsigned i = 0; i < e.writes; ++i)
        printf("%s[%u,%" PRIu32 "]", i ? "," : "", e.first+i, m->drum[e.first+i]);
    printf("],\"io\":[");
    if (e.output)
        printf("[\"%s\",%" PRIu64 "]", e.output == URAL1_PRINT ? "print" : "feed", e.value);
    printf("],\"decoder\":%u,\"device\":%u,\"zone\":%u,\"progress\":%u,"
           "\"length\":%u,\"committed\":%d,\"origin\":%u,\"original\":%u,"
           "\"idle\":\"%s\"}\n",
           m->decoder, m->device, m->zone, m->progress, m->length,
           e.committed, m->origin, m->original, idle[e.idle]);
}

struct counts {
    uint64_t tacts, instructions, magnetic_reads, printed;
};

static void vector(FILE *out, const uint64_t *v, unsigned count)
{
    fputc('[', out);
    for (unsigned i = 0; i < count; ++i)
        fprintf(out, "%s%" PRIu64, i ? "," : "", v[i]);
    fputc(']', out);
}

static void log_lamps(FILE *out, const struct ural1 *m, const struct ural1_lamps *l,
                      uint64_t tact)
{
    fprintf(out, "{\"tact\":%" PRIu64 ",\"pc\":%u,\"total\":%" PRIu64
            ",\"omega\":%" PRIu64 ",\"phi\":%" PRIu64 ",\"decoder\":",
            tact, m->origin, l->total, l->omega, l->phi);
    vector(out, l->decoder, 5);
    fputs(",\"counter\":", out);
    vector(out, l->counter, 11);
    fputs(",\"command\":", out);
    vector(out, l->command, 18);
    fputs(",\"s\":", out);
    vector(out, l->s, 37);
    fputs(",\"r\":", out);
    vector(out, l->r, 36);
    fputs("}\n", out);
}

static struct ural1_event traced_tact(FILE *out, struct ural1 *m, const struct counts *n,
                                      struct ural1_lamps *lamps)
{
    struct ural1_arithmetic t;
    uint64_t s = m->s, r = m->r;
    unsigned extra = m->extra;
    struct ural1_event event = ural1_tact_lamps(m, &t, lamps);
    if (!t.op)
        return event;
    fprintf(out, "{\"tact\":%" PRIu64 ",\"instruction\":%" PRIu64
            ",\"pc\":%u,\"command\":%u,\"op\":%u,\"phase\":%u,\"operand\":%" PRIu64
            ",\"before_s\":%" PRIu64 ",\"before_r\":%" PRIu64 ",\"before_extra\":%u"
            ",\"s\":%" PRIu64 ",\"r\":%" PRIu64 ",\"extra\":%u,\"omega\":%d,\"phi\":%d"
            ",\"correction\":%d",
            n->tacts+1, n->instructions+1, m->origin, m->original, t.op, t.phase, t.operand,
            s, r, extra, m->s, m->r, m->extra, m->omega, m->phi, t.correction);
    if (t.op == 007) {
        unsigned count = t.phase == 2 || t.phase == 3 ? 18 : 0;
        fprintf(out, ",\"quotient\":%" PRIu64 ",\"equal\":%d,\"remainders\":",
                m->quotient, m->equal_magnitudes);
        vector(out, t.division.remainders, count);
        fputs(",\"digits\":", out);
        vector(out, t.division.digits, count);
    } else {
        fprintf(out, ",\"factor\":%" PRIu64 ",\"unrounded\":%" PRIu64 ",\"partials\":",
                t.product.factor, t.product.unrounded);
        vector(out, t.product.partials, 35);
    }
    fputs("}\n", out);
    return event;
}

static void log_transfer(FILE *out, const struct ural1_transfer *t)
{
    static const char *const names[] = {"none", "punch", "read", "record"};
    fprintf(out, "transfer kind=%s full=%d count=%u last=%04o cell=%" PRIu64
            " lag=%" PRIu64 " coast=%u start=%" PRIu64 " origin=%" PRIu64 " zone=%" PRIu64 " loop=%" PRIu64
            " sl=%" PRIu64 " end=%" PRIu64 " stop=%" PRIu64 " done=%" PRIu64
            " words=%012" PRIo64 ",%012" PRIo64 ",%012" PRIo64 ",%012" PRIo64
            " s=%012" PRIo64 " r=%012" PRIo64 "\n",
            names[t->kind], t->full, t->count, t->last, t->cell, t->lag, t->coast, t->start, t->origin,
            t->zone, t->loop, t->sl, t->end, t->stop, t->done,
            t->words[0], t->words[1], t->words[2], t->words[3], t->s, t->r);
}

static void state(FILE *out, const struct ural1 *m, const struct counts *n, bool final,
                  bool elapsed)
{
    fprintf(out, "\"reason\":\"%s\",\"pc\":\"%04o\",\"command\":\"%06" PRIo32 "\""
            ",\"S\":\"%013" PRIo64 "\",\"R\":\"%012" PRIo64 "\",\"counter\":\"%04o\""
            ",\"phi\":%s,\"omega\":%s,\"tacts\":%" PRIu64 ",\"instructions\":%" PRIu64
            ",\"magnetic_reads\":%" PRIu64,
            final && !m->stop ? "budget" : reason[m->stop], m->pc, m->command,
            m->s, m->r, m->f, m->phi ? "true" : "false", m->omega ? "true" : "false",
            n->tacts, n->instructions, n->magnetic_reads);
    if (elapsed)
        fprintf(out, ",\"elapsed\":%" PRIu64, m->elapsed);
    fputs("}\n", out);
}

static void checkpoint(FILE *out, const struct ural1 *m, const struct counts *n,
                       enum ural1_device device)
{
    static const char *const names[] = {"pc", "punch", "play", "record"};
    fprintf(out, "{\"event\":\"%s\",\"origin\":\"%04o\",\"printed\":%" PRIu64 ",\"zone\":",
            m->stop ? "stop" : names[device], m->origin, n->printed);
    if (device)
        fprintf(out, "\"%04o\",", m->zone);
    else
        fputs("null,", out);
    state(out, m, n, false, false);
}

static bool tape(struct ural1_media *media, const char *path, bool magnetic)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return false;
    bool ok = false;
    if (fseek(f, 0, SEEK_END) == 0) {
        long size = ftell(f);
        if (size > 0 && size <= 4 * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0) {
            char *text = malloc(size + 1);
            if (text && fread(text, 1, size, f) == (size_t)size && !memchr(text, 0, size)) {
                text[size] = 0;
                ok = ural1_parse_tape(media, text, magnetic);
            }
            free(text);
        }
    }
    fclose(f);
    return ok;
}

static bool dump_drum(const struct ural1 *m, const char *path)
{
    FILE *out = fopen(path, "w");
    if (!out)
        return false;
    fprintf(out, "entry %04o\n", m->pc);
    for (unsigned i = 0; i < 2048; ++i)
        fprintf(out, "%04o %06" PRIo32 "\n", i, m->drum[i]);
    bool ok = !ferror(out);
    return !fclose(out) && ok;
}

static bool dump_magnetic(const struct ural1_media *media, const char *path)
{
    if (!media->count)
        return true;
    FILE *out = fopen(path, "w");
    if (!out)
        return false;
    for (unsigned number = 0; number <= 01177; ++number) {
        for (unsigned i = 0; i < media->count; ++i) {
            const struct ural1_zone *z = &media->zones[i];
            if (z->number != number)
                continue;
            fprintf(out, "zone %04o\n", number);
            for (unsigned k = 0; k < z->count; ++k)
                fprintf(out, "%06" PRIo32 "%s", z->halves[k],
                        (k & 1) || k+1 == z->count ? "\n" : "");
        }
    }
    bool ok = !ferror(out);
    return !fclose(out) && ok;
}

static bool aliases(const char *a, const char *b)
{
    if (!a || !b)
        return false;
    struct stat x, y;
    return !strcmp(a,b) || (!stat(a,&x) && !stat(b,&y) &&
                            x.st_dev == y.st_dev && x.st_ino == y.st_ino);
}

/* Two decimal numbers up to the 32-bit limit: punched tape, magnetic tape. */
static bool pair(const char *text, uint32_t value[2])
{
    for (unsigned i = 0; i < 2; ++i) {
        if (*text < '0' || *text > '9')
            return false;
        char *end;
        errno = 0;
        uintmax_t n = strtoumax(text, &end, 10);
        if (errno || n > UINT32_MAX || *end != (i ? '\0' : ','))
            return false;
        value[i] = n;
        text = end + 1;
    }
    return true;
}

int main(int argc, char **argv)
{
    static struct ural1_zone punched[128], magnetic[256];
    struct ural1 machine = {
        .punched = {.zones = punched, .capacity = 128},
        .magnetic = {.zones = magnetic, .capacity = 256}
    };
    uint64_t budget = 0;
    const char *path = NULL, *mount = NULL, *drum = NULL, *output = NULL;
    const char *checks = NULL, *arithmetic = NULL, *transfers = NULL, *exposure = NULL;
    uint64_t cell = URAL1_CELL_NS, start = 0, line = URAL1_LINE_NS;
    uint32_t lag[2] = {URAL1_PUNCHED_LAG_NS, URAL1_MAGNETIC_LAG_NS};
    uint32_t coast[2] = {URAL1_COAST_CELLS, URAL1_COAST_CELLS};
    bool summary = false, elapsed = false, selected[2048] = {false}, has_selection = false;
    unsigned stops[2048], count = 0, resume = 0;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--max-tacts") || !strcmp(arg, "--keys") ||
            !strcmp(arg, "--resume-at") || !strcmp(arg, "--checkpoint-at") ||
            !strcmp(arg, "--cell-time") || !strcmp(arg, "--tape-start") ||
            !strcmp(arg, "--line-time")) {
            bool select_pc = !strcmp(arg, "--checkpoint-at");
            bool octal = select_pc || !strcmp(arg, "--resume-at");
            if (++i == argc || argv[i][0] < '0' || argv[i][0] > '9')
                goto usage;
            char *end;
            errno = 0;
            uintmax_t value = strtoumax(argv[i], &end, octal ? 8 : 10);
            if (*end || errno || value > UINT64_MAX)
                goto usage;
            if (select_pc) {
                if (value > 03777)
                    goto usage;
                selected[value] = true;
                has_selection = true;
            } else if (octal) {
                if (value > 03777 || count == 2048)
                    goto usage;
                stops[count++] = value;
            } else if (!strcmp(arg, "--keys")) {
                if (value > 127)
                    goto usage;
                machine.keys = value;
            } else if (!strcmp(arg, "--cell-time")) {
                cell = value;
            } else if (!strcmp(arg, "--tape-start")) {
                start = value;
            } else if (!strcmp(arg, "--line-time")) {
                line = value;
            } else {
                budget = value;
            }
        } else if (!strcmp(arg, "--stop-phi") && !machine.response) {
            machine.response = URAL1_STOP;
        } else if (!strcmp(arg, "--block-phi") && !machine.response) {
            machine.response = URAL1_BLOCK;
        } else if (!strcmp(arg, "--magnetic-write")) {
            machine.magnetic.writable = true;
        } else if (!strcmp(arg, "--magnetic") && !mount && i+1 < argc) {
            mount = argv[++i];
        } else if (!strcmp(arg, "--dump-drum") && !drum && i+1 < argc) {
            drum = argv[++i];
        } else if (!strcmp(arg, "--dump-magnetic") && !output && i+1 < argc) {
            output = argv[++i];
        } else if (!strcmp(arg, "--summary")) {
            summary = true;
        } else if (!strcmp(arg, "--tape-lag") && i+1 < argc) {
            if (!pair(argv[++i], lag))
                goto usage;
        } else if (!strcmp(arg, "--tape-coast") && i+1 < argc) {
            if (!pair(argv[++i], coast))
                goto usage;
        } else if (!strcmp(arg, "--elapsed")) {
            elapsed = true;
        } else if (!strcmp(arg, "--transfers") && !transfers && i+1 < argc) {
            transfers = argv[++i];
        } else if (!strcmp(arg, "--lamps") && !exposure && i+1 < argc) {
            exposure = argv[++i];
        } else if (!strcmp(arg, "--checkpoints") && !checks && i+1 < argc) {
            checks = argv[++i];
        } else if (!strcmp(arg, "--arithmetic") && !arithmetic && i+1 < argc) {
            arithmetic = argv[++i];
        } else if (!path && arg[0] != '-') {
            path = arg;
        } else {
            goto usage;
        }
    }
    if (!path || !budget || (machine.magnetic.writable && !output) ||
        (has_selection && !checks) || (elapsed && !summary) ||
        cell > UINT32_MAX || line > UINT32_MAX ||
        !ural1_set_timing(&machine, cell, start, line) ||
        !ural1_set_tape_motion(&machine, false, lag[0], coast[0]) ||
        !ural1_set_tape_motion(&machine, true, lag[1], coast[1]))
        goto usage;
    /* Every output needs its own file. The two inputs may be the same. */
    const char *files[] = {path, mount, drum, output, checks, arithmetic, transfers,
                           exposure};
    for (unsigned i = 2; i < sizeof files / sizeof *files; ++i)
        for (unsigned j = 0; j < i; ++j)
            if (aliases(files[i], files[j]))
                goto usage;
    if (mount && !tape(&machine.magnetic, mount, true)) {
        fprintf(stderr, "%s: cannot load magnetic tape\n", mount);
        return 1;
    }
    const char *ext = strrchr(path, '.');
    if (ext && !strcmp(ext, ".upt")) {
        if (!tape(&machine.punched, path, false)) {
            fprintf(stderr, "%s: cannot load punched tape\n", path);
            return 1;
        }
        ural1_initial_start(&machine);
    } else {
        FILE *image = fopen(path, "r");
        if (!image) {
            perror(path);
            return 1;
        }
        bool ok = load(&machine, image);
        fclose(image);
        if (!ok) {
            fprintf(stderr, "%s: invalid drum image\n", path);
            return 1;
        }
    }
    enum { CHECKS, ARITHMETIC, TRANSFERS, LAMPS, LOGS };
    const char *names[LOGS] = {checks, arithmetic, transfers, exposure};
    FILE *logs[LOGS] = {NULL};
    for (unsigned i = 0; i < LOGS; ++i) {
        if (names[i] && !(logs[i] = fopen(names[i], "w"))) {
            perror(names[i]);
            while (i--)
                if (logs[i])
                    fclose(logs[i]);
            return 1;
        }
    }
    FILE *log = logs[CHECKS], *moves = logs[TRANSFERS];
    struct counts n = {0};
    /* Stream even a large printer roll without storing it in memory. */
    if (summary)
        fputs("{\"printer\":[", stdout);
    while (n.tacts < budget && !machine.stop) {
        enum ural1_device device = machine.device;
        struct ural1_lamps lit = {0}, *lamps = logs[LAMPS] ? &lit : NULL;
        struct ural1_event event = logs[ARITHMETIC]
            ? traced_tact(logs[ARITHMETIC], &machine, &n, lamps)
            : ural1_tact_lamps(&machine, NULL, lamps);
        ++n.tacts;
        if (lamps)
            log_lamps(logs[LAMPS], &machine, lamps, n.tacts);
        n.instructions += event.done;
        n.magnetic_reads += event.done && device == URAL1_PLAY;
        if (moves && event.done && device)
            log_transfer(moves, &machine.transfer);
        if (!summary)
            report(&machine, event);
        if (event.output) {
            if (summary) {
                if (n.printed)
                    putchar(',');
                if (event.output == URAL1_PRINT)
                    printf("\"%012" PRIo64 "\"", event.value);
                else
                    fputs("\"\"", stdout);
            }
            ++n.printed;
        }
        if (log && (machine.stop || (event.done && (device || selected[machine.pc]))))
            checkpoint(log, &machine, &n, device);
        if (machine.stop == URAL1_HALT && resume < count && stops[resume] == machine.origin) {
            ++resume;
            ural1_resume(&machine);
        }
    }
    if (summary) {
        fputs("],", stdout);
        state(stdout, &machine, &n, true, elapsed);
    }
    bool failed = false;
    for (unsigned i = 0; i < LOGS; ++i) {
        if (!logs[i])
            continue;
        bool ok = !ferror(logs[i]);
        if (fclose(logs[i]) || !ok) {
            perror(names[i]);
            failed = true;
        }
    }
    if (failed)
        return 1;
    if (drum && !dump_drum(&machine, drum)) {
        perror(drum);
        return 1;
    }
    if (output && !dump_magnetic(&machine.magnetic, output)) {
        perror(output);
        return 1;
    }
    return fflush(stdout) || ferror(stdout);
usage:
    fputs("usage: ural1-run image.mem|image.upt --max-tacts N [--stop-phi|--block-phi] "
          "[--keys MASK] [--magnetic PATH] [--magnetic-write --dump-magnetic PATH] "
          "[--resume-at OCTAL]... [--dump-drum PATH] [--summary] [--arithmetic PATH] "
          "[--checkpoints PATH [--checkpoint-at OCTAL]...] [--cell-time NS] "
          "[--tape-start NS] [--line-time NS] [--tape-lag PUNCHED,MAGNETIC] "
          "[--tape-coast PUNCHED,MAGNETIC] [--elapsed] [--transfers PATH] [--lamps PATH]\n", stderr);
    return 2;
}
