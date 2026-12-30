/* hhperf: line-level sampling profiler for a running game on the Miyoo Mini (Cortex-A7 PMU through perf_event_open).
 * It attaches from outside (no change to the game), samples every thread and writes how often each address was seen.
 *   hhperf -n pd -w 30 -t 20 -o out.txt [-p period] [-e cycles|inst|l1d|l2|br|rXX]
 * -n process name (waited for), -w seconds after it appears, -t seconds sampled. Lines: "T <i> <tid> <samples> <ms cpu>
 * <name>", "P <i> <pc> <n>", "L <i> <pc> <lr> <n>" (code outside the game's own text: who called), "map ..." */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <linux/perf_event.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define MAXT 24
#define PAGES 64
#define MAXS 700000
typedef struct { uint32_t pc, lr, t; } S;
static S *sS; static unsigned sN, sLost;
static struct { int tid, fd; char name[32]; struct perf_event_mmap_page *m; unsigned n; double cpu0, cpu1; } T[MAXT];
static int sT;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int read_line(const char *p, char *b, int n) {
    FILE *f = fopen(p, "r"); if (!f) return 0;
    const int ok = fgets(b, n, f) != NULL; fclose(f);
    if (ok) b[strcspn(b, "\n")] = 0;
    return ok;
}
static int find_proc(const char *name) {
    DIR *d = opendir("/proc"); struct dirent *e; int r = 0; char p[64], b[64];
    if (!d) return 0;
    while (!r && (e = readdir(d))) {
        const int pid = atoi(e->d_name); if (pid <= 0) continue;
        snprintf(p, sizeof p, "/proc/%d/comm", pid);
        if (read_line(p, b, sizeof b) && !strcmp(b, name)) r = pid;
        if (!r) { /* a program started through a loader or a script shows another name: its command line's first word */
            snprintf(p, sizeof p, "/proc/%d/cmdline", pid);
            FILE *f = fopen(p, "r"); char c[128] = ""; if (f) { const size_t k = fread(c, 1, sizeof c - 1, f); c[k] = 0; fclose(f); }
            const char *s = strrchr(c, '/'); if (s && !strcmp(s + 1, name)) r = pid;
        }
    }
    closedir(d); return r;
}
static double cpu_ms(int pid, int tid) { /* /proc/pid/task/tid/schedstat: ns on a core */
    char p[96], b[128]; snprintf(p, sizeof p, "/proc/%d/task/%d/schedstat", pid, tid);
    return read_line(p, b, sizeof b) ? strtod(b, NULL) / 1e6 : 0;
}
static void drain(int i) {
    struct perf_event_mmap_page *m = T[i].m;
    const uint64_t head = __atomic_load_n(&m->data_head, __ATOMIC_ACQUIRE);
    uint64_t tail = m->data_tail; const unsigned size = PAGES * 4096; const uint8_t *base = (const uint8_t *)m + 4096;
    while (tail < head) {
        uint64_t rec[16]; struct perf_event_header h;
        memcpy(&h, base + (tail & (size - 1)), sizeof h); /* (records are 8-byte aligned) */
        if (h.size < 8) break;
        const unsigned len = h.size < sizeof rec ? h.size : (unsigned)sizeof rec;
        for (unsigned k = 0; k < len / 8; k++) memcpy(&rec[k], base + ((tail + k * 8) & (size - 1)), 8);
        if (h.type == PERF_RECORD_SAMPLE) { /* header, ip, pid/tid, regs abi, lr */
            if (sN < MAXS) { S *s = &sS[sN++]; s->pc = (uint32_t)rec[1]; s->t = (uint32_t)i; s->lr = len >= 40 && rec[3] ? (uint32_t)rec[4] : 0; T[i].n++; }
            else sLost++;
        } else if (h.type == PERF_RECORD_LOST) sLost += (unsigned)rec[2];
        tail += h.size;
    }
    __atomic_store_n(&m->data_tail, tail, __ATOMIC_RELEASE);
}
static int cmp(const void *a, const void *b) {
    const S *x = a, *y = b;
    if (x->t != y->t) return x->t < y->t ? -1 : 1;
    if (x->pc != y->pc) return x->pc < y->pc ? -1 : 1;
    return (x->lr > y->lr) - (x->lr < y->lr);
}
int main(int argc, char **argv) {
    const char *name = "pd", *out = "hhperf.txt", *ev = "cycles"; double w = 0, dur = 20; unsigned period = 0; int c;
    while ((c = getopt(argc, argv, "n:w:t:o:p:e:")) != -1) {
        if (c == 'n') name = optarg; else if (c == 'w') w = atof(optarg); else if (c == 't') dur = atof(optarg);
        else if (c == 'o') out = optarg; else if (c == 'p') period = (unsigned)atoi(optarg); else if (c == 'e') ev = optarg; else return 2;
    }
    struct perf_event_attr a; memset(&a, 0, sizeof a);
    a.size = sizeof a; a.type = PERF_TYPE_RAW;
    if (!strcmp(ev, "cycles")) { a.config = 0x11; if (!period) period = 300007; }
    else if (!strcmp(ev, "inst")) { a.config = 0x08; if (!period) period = 200003; }
    else if (!strcmp(ev, "l1d")) { a.config = 0x03; if (!period) period = 4001; }
    else if (!strcmp(ev, "l2")) { a.config = 0x17; if (!period) period = 1009; }
    else if (!strcmp(ev, "br")) { a.config = 0x10; if (!period) period = 1009; }
    else if (ev[0] == 'r') { a.config = strtoul(ev + 1, NULL, 16); if (!period) period = 10007; }
    else return 2;
    a.sample_period = period; a.sample_type = PERF_SAMPLE_IP | PERF_SAMPLE_TID | PERF_SAMPLE_REGS_USER; a.sample_regs_user = 1ull << 14;
    a.disabled = 1; a.exclude_hv = 1;
    sS = malloc(MAXS * sizeof *sS); if (!sS) return 1;
    int pid = 0; const double t00 = now();
    while (!(pid = find_proc(name))) { if (now() - t00 > 60) { fprintf(stderr, "hhperf: no process %s\n", name); return 1; } usleep(100000); }
    usleep((useconds_t)(w * 1e6));
    char p[96], b[64]; snprintf(p, sizeof p, "/proc/%d/task", pid);
    DIR *d = opendir(p); struct dirent *e; if (!d) { fprintf(stderr, "hhperf: the process is gone\n"); return 1; }
    while ((e = readdir(d)) && sT < MAXT) {
        const int tid = atoi(e->d_name); if (tid <= 0) continue;
        const int fd = (int)syscall(__NR_perf_event_open, &a, tid, -1, -1, 0);
        if (fd < 0) { fprintf(stderr, "hhperf: tid %d: %s\n", tid, strerror(errno)); continue; }
        void *m = mmap(NULL, (PAGES + 1) * 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (m == MAP_FAILED) { fprintf(stderr, "hhperf: mmap: %s\n", strerror(errno)); close(fd); continue; }
        snprintf(p, sizeof p, "/proc/%d/task/%d/comm", pid, tid); if (!read_line(p, b, sizeof b)) strcpy(b, "?");
        T[sT].tid = tid; T[sT].fd = fd; T[sT].m = m; snprintf(T[sT].name, sizeof T[sT].name, "%s", b); sT++;
    }
    closedir(d); if (!sT) return 1;
    for (int i = 0; i < sT; i++) { T[i].cpu0 = cpu_ms(pid, T[i].tid); ioctl(T[i].fd, PERF_EVENT_IOC_ENABLE, 0); }
    const double t0 = now();
    while (now() - t0 < dur) { usleep(20000); for (int i = 0; i < sT; i++) drain(i); }
    for (int i = 0; i < sT; i++) { ioctl(T[i].fd, PERF_EVENT_IOC_DISABLE, 0); T[i].cpu1 = cpu_ms(pid, T[i].tid); drain(i); }
    const double el = now() - t0;
    FILE *f = fopen(out, "w"); if (!f) return 1;
    fprintf(f, "hhperf event %s period %u seconds %.3f samples %u lost %u\n", ev, period, el, sN, sLost);
    for (int i = 0; i < sT; i++) fprintf(f, "T %d %d %u %.1f %s\n", i, T[i].tid, T[i].n, T[i].cpu1 - T[i].cpu0, T[i].name);
    qsort(sS, sN, sizeof *sS, cmp);
    for (unsigned i = 0, j; i < sN; i = j) {
        for (j = i; j < sN && sS[j].t == sS[i].t && sS[j].pc == sS[i].pc; j++) {}
        fprintf(f, "P %u %x %u\n", sS[i].t, sS[i].pc, j - i);
    }
    for (unsigned i = 0, j; i < sN; i = j) {
        for (j = i; j < sN && !cmp(&sS[i], &sS[j]); j++) {}
        if (sS[i].pc >= 0x10000000u) fprintf(f, "L %u %x %x %u\n", sS[i].t, sS[i].pc, sS[i].lr, j - i);
    }
    snprintf(p, sizeof p, "/proc/%d/maps", pid);
    FILE *g = fopen(p, "r"); char l[512];
    if (g) { while (fgets(l, sizeof l, g)) if (strstr(l, "r-xp")) fprintf(f, "map %s", l); fclose(g); }
    fclose(f);
    fprintf(stderr, "hhperf: %u samples in %.1f s, %u lost, %d threads -> %s\n", sN, el, sLost, sT, out);
    return 0;
}
