#ifndef VIRU_H
#define VIRU_H
#include <stdint.h>
#include <stddef.h>
#define VIRU_VERSION "0.7"
#ifndef VIRU_ARCH
#define VIRU_ARCH "i386, 32 bits"
#endif
void *kmalloc(size_t n);
void kfree(void *p);
void *memset(void *d, int c, size_t n);
void *memcpy(void *d, const void *s, size_t n);
void kprintf(const char *f, ...);
uint32_t kticks(void);
int kgetc(void);
void kshell_exec(char *line);
void kreboot(void);
void khalt(void);
int krtc(int *h, int *m);
uint32_t kram_kb(void);
void kzram_stats(uint64_t *pages, uint64_t *bytes, uint64_t *dropped, uint64_t *zero);
void kzram_set(int on);
int kzram_on(void);
extern void (*kcon_hook)(char);

extern int kattach_pid;
extern char kshell_cwd[96];
extern void (*kproc_done)(int pid, int code);
void kinput_event(int type, int code, int value);
void kproc_key(int c);

static inline int k_strlen(const char *s) {
    int n = 0;
    while (s[n])
        n++;
    return n;
}
static inline int k_strcmp(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}
static inline void k_strcpy(char *d, const char *s, int max) {
    int i = 0;
    for (; i < max - 1 && s[i]; i++)
        d[i] = s[i];
    d[i] = 0;
}
static inline int k_startswith(const char *s, const char *p) {
    while (*p) {
        if (*s++ != *p++)
            return 0;
    }
    return 1;
}
static inline int k_min(int a, int b) {
    return a < b ? a : b;
}
static inline int k_max(int a, int b) {
    return a > b ? a : b;
}
#endif
