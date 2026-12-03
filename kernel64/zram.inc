#define ZM 0x400ull
static u64 zr_pages, zr_zero, zr_bytes, zr_dropped, zr_in, zr_out;
static int zr_global_off;
static inline u8 *zr_blob(u64 e) {
    return (u8 *)(uintptr_t)(((e >> 12) & ((1ull << 40) - 1)) << 4);
}

static inline u32 rd32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}
static int lz_comp(const u8 *src, u8 *dst, int dmax) {
    static u16 tab[1024];
    memset(tab, 0, sizeof tab);
    int ip = 0, anchor = 0, op = 0;
    while (ip + 12 < 4096) {
        u32 v = rd32(src + ip);
        int h = (int)((v * 2654435761u) >> 22);
        int ref = (int)tab[h] - 1;
        tab[h] = (u16)(ip + 1);
        if (ref < 0 || rd32(src + ref) != v) {
            ip++;
            continue;
        }
        int ml = 4;
        while (ip + ml < 4096 && src[ref + ml] == src[ip + ml])
            ml++;
        int ll = ip - anchor;
        if (op + 1 + ll + ll / 255 + 2 + (ml - 4) / 255 + 2 > dmax)
            return 0;
        u8 *tok = dst + op++;
        *tok = (u8)((ll >= 15 ? 15 : ll) << 4 | ((ml - 4) >= 15 ? 15 : (ml - 4)));
        if (ll >= 15) {
            int r = ll - 15;
            while (r >= 255) {
                dst[op++] = 255;
                r -= 255;
            }
            dst[op++] = (u8)r;
        }
        memcpy(dst + op, src + anchor, (size_t)ll);
        op += ll;
        int off = ip - ref;
        dst[op++] = (u8)off;
        dst[op++] = (u8)(off >> 8);
        if (ml - 4 >= 15) {
            int r = ml - 4 - 15;
            while (r >= 255) {
                dst[op++] = 255;
                r -= 255;
            }
            dst[op++] = (u8)r;
        }
        ip += ml;
        anchor = ip;
    }
    int ll = 4096 - anchor;
    if (op + 1 + ll + ll / 255 + 1 > dmax)
        return 0;
    dst[op++] = (u8)((ll >= 15 ? 15 : ll) << 4);
    if (ll >= 15) {
        int r = ll - 15;
        while (r >= 255) {
            dst[op++] = 255;
            r -= 255;
        }
        dst[op++] = (u8)r;
    }
    memcpy(dst + op, src + anchor, (size_t)ll);
    op += ll;
    return op;
}
static int lz_decomp(const u8 *src, int n, u8 *dst) {
    int ip = 0, op = 0;
    while (ip < n) {
        int t = src[ip++], ll = t >> 4;
        if (ll == 15) {
            int b;
            do {
                if (ip >= n)
                    return -1;
                b = src[ip++];
                ll += b;
            } while (b == 255);
        }
        if (op + ll > 4096 || ip + ll > n)
            return -1;
        memcpy(dst + op, src + ip, (size_t)ll);
        op += ll;
        ip += ll;
        if (op == 4096)
            return ip == n ? 0 : -1;
        if (ip + 2 > n)
            return -1;
        int off = src[ip] | (src[ip + 1] << 8);
        ip += 2;
        int ml = (t & 15) + 4;
        if ((t & 15) == 15) {
            int b;
            do {
                if (ip >= n)
                    return -1;
                b = src[ip++];
                ml += b;
            } while (b == 255);
        }
        if (off <= 0 || off > op || op + ml > 4096)
            return -1;
        for (int k = 0; k < ml; k++) {
            dst[op] = dst[op - off];
            op++;
        }
    }
    return op == 4096 ? 0 : -1;
}

static void zr_drop_entry(Proc *pr, u64 e) {
    u8 *b = zr_blob(e);
    if (b) {
        zr_bytes -= (u64)(b[0] | (b[1] << 8));
        kfree(b);
    } else if (zr_zero)
        zr_zero--;
    if (zr_pages)
        zr_pages--;
    if (pr && pr->zr_n)
        pr->zr_n--;
}
static int zr_fill(u64 e, u8 *page) {
    u8 *b = zr_blob(e);
    if (!b) {
        memset(page, 0, 4096);
        return 0;
    }
    int n = b[0] | (b[1] << 8);
    return lz_decomp(b + 2, n, page);
}
static int zr_swapin(Proc *pr, u64 *pt) {
    u64 e = *pt;
    u64 *p = pg_new(pr);
    if (!p)
        return -1;
    if (*pt != e) {
        p[0] = (u64)(uintptr_t)pr->freepg;
        pr->freepg = p;
        return 0;
    }
    if (zr_fill(e, (u8 *)p)) {
        kprintf("[zram] bloque comprimido danado\n");
        return -1;
    }
    zr_drop_entry(pr, e);
    zr_in++;
    *pt = (u64)(uintptr_t)p | (e & 0x1FEull & ~(ZM | 0x20ull)) | 1;
    return 0;
}
static void zr_release_cb(Proc *pr, u64 *p, u64 arg) {
    (void)arg;
    u64 e = *p;
    if (!(e & 1) && (e & ZM)) {
        zr_drop_entry(pr, e);
        *p = 0;
    }
}
static void zr_teardown(Proc *pr) {
    if (pr->zr_n && pr->pml4)
        pt_walk(pr, USER_MIN, USER_MAX, zr_release_cb, 0);
    pr->zr_n = 0;
}

static int zr_need(Proc *pr) {
    if (zr_global_off || pr->zr_off)
        return 0;
    if (pr->slab_n && pr->slab_used < slab_cap(pr->slab_n - 1))
        return 0;
    uint64_t used, fr;
    kheap_info(&used, &fr);
    uint64_t lim = (used + fr) / 12;
    if (lim < (32ull << 20))
        lim = 32ull << 20;
    return fr < lim;
}
static int zr_reclaim(Proc *pr, int want) {
    if (zr_global_off || pr->zr_off || !pr->pml4)
        return 0;
    static u8 tmp[4096];
    int got = 0;
    long seen = 0;
    u64 va = pr->zr_hand;
    if (va < USER_MIN || va >= USER_MAX)
        va = USER_MIN;
    int laps = 0;
    while (got < want && laps < 3 && seen < 600000) {
        if (va >= USER_MAX) {
            va = USER_MIN;
            laps++;
            continue;
        }
        u64 *t = pr->pml4;
        u64 e4 = t[(va >> 39) & 511];
        if (!(e4 & 1)) {
            va = (va | ((1ull << 39) - 1)) + 1;
            continue;
        }
        t = (u64 *)(uintptr_t)(e4 & ~0xFFFull);
        u64 e3 = t[(va >> 30) & 511];
        if (!(e3 & 1) || (e3 & 0x80)) {
            va = (va | ((1ull << 30) - 1)) + 1;
            continue;
        }
        t = (u64 *)(uintptr_t)(e3 & ~0xFFFull);
        u64 e2 = t[(va >> 21) & 511];
        if (!(e2 & 1) || (e2 & 0x80)) {
            va = (va | ((1ull << 21) - 1)) + 1;
            continue;
        }
        t = (u64 *)(uintptr_t)(e2 & ~0xFFFull);
        u64 *p = &t[(va >> 12) & 511], e = *p;
        u64 here = va;
        va += 4096;
        seen++;
        if (!(e & 1) || (e & 0x200) || here < USER_MIN)
            continue;
        if (e & 0x20) {
            *p = e & ~0x20ull;
            continue;
        }
        u8 *pg = (u8 *)(uintptr_t)(e & ~0xFFFull);
        int vi = vma_find(pr, here);
        if (vi >= 0 && pr->vma[vi].kind == VK_FILE && pr->vma[vi].node && !(e & 0x40)) {
            *p = 0;
            *(u64 *)(uintptr_t)pg = (u64)(uintptr_t)pr->freepg;
            pr->freepg = (u64 *)(uintptr_t)pg;
            got++;
            zr_dropped++;
            continue;
        }
        int zero = 1;
        {
            const u64 *q = (const u64 *)pg;
            for (int k = 0; k < 512; k++)
                if (q[k]) {
                    zero = 0;
                    break;
                }
        }
        u8 *b = 0;
        if (!zero) {
            int c = lz_comp(pg, tmp, 3000);
            if (!c) {
                *p = e | 0x20;
                continue;
            }
            b = kmalloc((size_t)c + 2);
            if (!b)
                break;
            b[0] = (u8)c;
            b[1] = (u8)(c >> 8);
            memcpy(b + 2, tmp, (size_t)c);
            zr_bytes += (u64)c;
        } else
            zr_zero++;
        *p = (((u64)(uintptr_t)b >> 4) << 12) | (e & 0x1FEull & ~0x20ull) | ZM;
        *(u64 *)(uintptr_t)pg = (u64)(uintptr_t)pr->freepg;
        pr->freepg = (u64 *)(uintptr_t)pg;
        zr_pages++;
        zr_out++;
        pr->zr_n++;
        got++;
    }
    pr->zr_hand = va;
    return got;
}
void kzram_stats(uint64_t *pages, uint64_t *bytes, uint64_t *dropped, uint64_t *zero) {
    *pages = zr_pages;
    *bytes = zr_bytes;
    *dropped = zr_dropped;
    *zero = zr_zero;
}
void kzram_set(int on) {
    zr_global_off = !on;
}
int kzram_on(void) {
    return !zr_global_off;
}
