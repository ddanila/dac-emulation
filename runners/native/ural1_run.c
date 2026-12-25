#include "ural1.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool load(struct ural1 *m, FILE *image)
{
    char line[128], tail;
    unsigned entry, addr, word;
    if (!fgets(line, sizeof line, image) ||
        sscanf(line, "entry %4o %c", &entry, &tail) != 1 || entry > 03777)
        return false;
    while (fgets(line, sizeof line, image)) {
        if (sscanf(line, "%4o %6o %c", &addr, &word, &tail) != 2 || addr > 03777)
            return false;
        m->drum[addr] = word;
    }
    ural1_fetch(m, entry);
    return !ferror(image);
}

static void report(const struct ural1 *m, struct ural1_event e)
{
    static const char *const reason[] = {"none", "halt", "overflow", "unsupported"};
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
    puts("]}");
}

int main(int argc, char **argv)
{
    struct ural1 machine = {0};
    uint64_t budget = 0;
    const char *path = NULL;
    for (int i = 1; i < argc; ++i) {
        const char *arg = argv[i];
        if (!strcmp(arg, "--max-tacts") || !strcmp(arg, "--keys")) {
            if (++i == argc || !*argv[i] || argv[i][0] == '-')
                goto usage;
            char *end;
            errno = 0;
            uintmax_t value = strtoumax(argv[i], &end, 10);
            if (*end || errno || value > UINT64_MAX)
                goto usage;
            if (!strcmp(arg, "--keys")) {
                if (value > 127)
                    goto usage;
                machine.keys = value;
            } else {
                budget = value;
            }
        } else if (!strcmp(arg, "--stop-phi") && !machine.response) {
            machine.response = URAL1_STOP;
        } else if (!strcmp(arg, "--block-phi") && !machine.response) {
            machine.response = URAL1_BLOCK;
        } else if (!path && arg[0] != '-') {
            path = arg;
        } else {
            goto usage;
        }
    }
    if (!path || !budget)
        goto usage;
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
    while (budget-- && !machine.stop) {
        struct ural1_event event = ural1_tact(&machine);
        report(&machine, event);
    }
    return fflush(stdout) || ferror(stdout);
usage:
    fputs("usage: ural1-run image.mem --max-tacts N [--stop-phi|--block-phi] [--keys MASK]\n", stderr);
    return 2;
}
