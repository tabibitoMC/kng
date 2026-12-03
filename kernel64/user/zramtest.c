#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#define SAY(...)             \
    do {                     \
        printf(__VA_ARGS__); \
        fflush(stdout);      \
    } while (0)
static void fill(unsigned char *p, size_t i) {
    unsigned long long *q = (unsigned long long *)p;
    q[0] = i * 0x9E3779B97F4A7C15ull;
    q[1] = ~i;
    for (int k = 16; k < 4096; k++)
        p[k] = (unsigned char)((i * 7 + k / 64) & 0x3F);
    if (i % 5 == 0)
        for (int k = 100; k < 600; k++)
            p[k] = (unsigned char)((i * 2654435761u) >> ((k % 4) * 8)) ^ (unsigned char)k;
}
static int check(const unsigned char *p, size_t i) {
    static unsigned char b[4096];
    fill(b, i);
    return memcmp(p, b, 4096) == 0;
}
int main(int argc, char **argv) {
    size_t mb = argc > 1 ? (size_t)atoi(argv[1]) : 300, np = mb * 256;
    int bad = 0;
    unsigned char *a = mmap(0, np * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (a == MAP_FAILED) {
        SAY("zramtest: mmap fallo\n");
        return 1;
    }
    for (size_t i = 0; i < np; i++) {
        fill(a + i * 4096, i);
        if (i % (64 * 256) == 0)
            SAY("  escrito %zu MB\n", i / 256);
    }
    SAY("zramtest: %zu MB escritos\n", mb);
    for (int pass = 0; pass < 2; pass++)
        for (size_t i = 0; i < np; i++)
            if (!check(a + i * 4096, i)) {
                if (bad < 5)
                    SAY("  pagina %zu MAL\n", i);
                bad++;
            }
    SAY("zramtest: lectura (2 pasadas) %s\n", bad ? "FALLO" : "ok");
    size_t keep = 32 * 256;
    munmap(a + keep * 4096, (np - keep) * 4096);
    pid_t c = fork();
    if (c == 0) {
        int b = 0;
        for (size_t i = 0; i < keep; i++)
            if (!check(a + i * 4096, i))
                b++;
        _exit(b ? 3 : 0);
    }
    int st = 0;
    waitpid(c, &st, 0);
    SAY("zramtest: hijo tras fork %s (estado %d)\n", WIFEXITED(st) && WEXITSTATUS(st) == 0 ? "ok" : "FALLO", st);
    if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0))
        bad++;
    for (size_t i = 0; i < keep; i++)
        if (!check(a + i * 4096, i))
            bad++;

    int fd = open("/tmp/zr.dat", O_RDWR | O_CREAT | O_TRUNC, 0644);
    static unsigned char pg[4096];
    for (int i = 0; i < 2048; i++) {
        fill(pg, (size_t)i + 777);
        if (write(fd, pg, 4096) != 4096)
            bad++;
    }
    unsigned char *m = mmap(0, 2048 * 4096, PROT_READ, MAP_PRIVATE, fd, 0);
    if (m == MAP_FAILED)
        bad++;
    else {
        for (int i = 0; i < 2048; i++)
            if (!check(m + (size_t)i * 4096, (size_t)i + 777))
                bad++;
        size_t n2 = (mb > 232 ? mb - 32 : 200) * 256;
        unsigned char *b = mmap(0, n2 * 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (b != MAP_FAILED) {
            for (size_t i = 0; i < n2; i++)
                fill(b + i * 4096, i + 99999);
            for (size_t i = 0; i < n2; i += 17)
                if (!check(b + i * 4096, i + 99999))
                    bad++;
        }
        for (int i = 0; i < 2048; i++)
            if (!check(m + (size_t)i * 4096, (size_t)i + 777)) {
                if (bad < 10)
                    SAY("  archivo pagina %d MAL\n", i);
                bad++;
            }
    }
    SAY("zramtest resultado: %s (%d errores)\n", bad ? "FALLO" : "TODO OK", bad);
    return bad ? 1 : 0;
}
