#include "viru.h"
#include "fs.h"
#include "usb.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#if !defined(__x86_64__)
int ntfs_mount_usb(int id, uint32_t part, FsNode *dir, uint64_t budget, char *label, int lmax, int *files) {
    (void)id;
    (void)part;
    (void)dir;
    (void)budget;
    (void)label;
    (void)lmax;
    (void)files;
    return -1;
}
#else

typedef struct {
    int id;
    u32 part, bps, cb, recsz, idxsz;
    u8 *mftruns;
    int mftrl;
    u64 budget, used;
    int files, skipped;
    char label[40];
} Ntfs;

static inline u16 n16(const u8 *p) {
    return (u16)(p[0] | p[1] << 8);
}
static inline u32 n32(const u8 *p) {
    return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}
static inline u64 n64(const u8 *p) {
    return (u64)n32(p) | (u64)n32(p + 4) << 32;
}
static int nrd(Ntfs *v, u64 byte, u32 len, u8 *out) {
    u64 s = byte / 512;
    u32 skip = (u32)(byte % 512), secs = (skip + len + 511) / 512;
    if (!skip && !(len % 512))
        return usb_disk_read(v->id, v->part + (u32)s, secs, out);
    u8 *t = kmalloc((size_t)secs * 512);
    if (!t)
        return -1;
    int r = usb_disk_read(v->id, v->part + (u32)s, secs, t);
    if (!r)
        memcpy(out, t + skip, len);
    kfree(t);
    return r;
}

typedef struct {
    u64 vcn, lcn, len;
    int sparse;
} Run;

static int runs_decode(const u8 *p, const u8 *end, Run *out, int max) {
    u64 vcn = 0;
    int64_t lcn = 0;
    int n = 0;
    while (p < end && *p && n < max) {
        int ls = *p & 15, os = *p >> 4;
        p++;
        if (!ls || ls > 8 || os > 8 || p + ls + os > end)
            return -1;
        u64 len = 0;
        for (int i = 0; i < ls; i++)
            len |= (u64)p[i] << (8 * i);
        p += ls;
        int64_t off = 0;
        if (os) {
            for (int i = 0; i < os; i++)
                off |= (int64_t)p[i] << (8 * i);
            if (p[os - 1] & 0x80)
                off |= -((int64_t)1 << (8 * os));
            p += os;
            lcn += off;
        }
        out[n].vcn = vcn;
        out[n].lcn = (u64)lcn;
        out[n].len = len;
        out[n].sparse = os == 0;
        vcn += len;
        n++;
    }
    return n;
}
static int read_runs(Ntfs *v, const Run *r, int nr, u64 off, u64 len, u8 *out) {
    while (len) {
        u64 vcn = off / v->cb, in = off % v->cb;
        int k = -1;
        for (int i = 0; i < nr; i++)
            if (vcn >= r[i].vcn && vcn < r[i].vcn + r[i].len)
                k = i;
        if (k < 0)
            return -1;
        u64 avail = (r[k].vcn + r[k].len - vcn) * v->cb - in, take = len < avail ? len : avail;
        if (take > 65536)
            take = 65536;
        if (r[k].sparse)
            memset(out, 0, take);
        else if (nrd(v, (r[k].lcn + (vcn - r[k].vcn)) * v->cb + in, (u32)take, out))
            return -1;
        out += take;
        off += take;
        len -= take;
    }
    return 0;
}
static int fixup(u8 *rec, u32 size) {
    u16 uo = n16(rec + 4), uc = n16(rec + 6);
    if ((u32)uo + (u32)uc * 2 > size || uc < 1)
        return -1;
    for (u32 i = 1; i < uc && i * 512 <= size; i++) {
        u8 *e = rec + i * 512 - 2;
        if (e[0] != rec[uo] || e[1] != rec[uo + 1])
            return -1;
        e[0] = rec[uo + i * 2];
        e[1] = rec[uo + i * 2 + 1];
    }
    return 0;
}
static u8 *find_attr(u8 *rec, u32 size, u32 type, int unnamed) {
    u32 o = n16(rec + 20);
    while (o + 16 <= size) {
        u32 t = n32(rec + o), l = n32(rec + o + 4);
        if (t == 0xFFFFFFFF || l < 16 || o + l > size)
            break;
        if (t == type && (!unnamed || rec[o + 9] == 0))
            return rec + o;
        o += l;
    }
    return 0;
}
static int read_rec(Ntfs *v, u64 num, u8 *buf) {
    Run r[64];
    u8 *a = v->mftruns;
    int n = runs_decode(a, a + v->mftrl, r, 64);
    if (n <= 0 || read_runs(v, r, n, num * v->recsz, v->recsz, buf))
        return -1;
    if (buf[0] != 'F' || buf[1] != 'I' || buf[2] != 'L' || buf[3] != 'E')
        return -1;
    if (fixup(buf, v->recsz))
        return -1;
    return (n16(buf + 22) & 1) ? 0 : -1;
}
static int attr_runs(u8 *a, Run *r, int max) {
    u32 l = n32(a + 4);
    u16 ro = n16(a + 32);
    if (ro >= l)
        return -1;
    return runs_decode(a + ro, a + l, r, max);
}

static int u16_utf8(const u8 *p, int n, char *o, int max) {
    int k = 0;
    for (int i = 0; i < n; i++) {
        u16 c = n16(p + i * 2);
        if (c < 0x80) {
            if (k < max - 1)
                o[k++] = (char)c;
        } else if (c < 0x800) {
            if (k < max - 2) {
                o[k++] = (char)(0xC0 | (c >> 6));
                o[k++] = (char)(0x80 | (c & 0x3F));
            }
        } else if (k < max - 1)
            o[k++] = '_';
    }
    o[k] = 0;
    for (int i = 0; i < k; i++)
        if (o[i] == '/' || o[i] == '\\')
            o[i] = '_';
    return k;
}

static void load_file(Ntfs *v, FsNode *dir, const char *name, u64 ref) {
    if (fs_find(dir, name))
        return;
    u8 *rec = kmalloc(v->recsz);
    if (!rec)
        return;
    const char *why = 0;
    u8 *data = 0;
    u64 size = 0;
    if (read_rec(v, ref, rec))
        why = "no se pudo leer";
    else {
        u8 *a = find_attr(rec, v->recsz, 0x80, 1);
        if (!a)
            why = "formato no compatible (lista de atributos)";
        else if (!a[8]) {
            size = n32(a + 16);
            data = kmalloc(size + 1);
            if (data)
                memcpy(data, a + n16(a + 20), size);
        } else if (n16(a + 12) & 0xFF)
            why = "esta comprimido o cifrado";
        else {
            size = n64(a + 48);
            u64 left = v->budget > v->used ? v->budget - v->used : 0;
            if (size > left || size > (512u << 20))
                why = "es demasiado grande";
            else {
                Run r[256];
                int n = attr_runs(a, r, 256);
                data = kmalloc(size + 1);
                if (n <= 0 || !data || (size && read_runs(v, r, n, 0, size, data))) {
                    if (data)
                        kfree(data);
                    data = 0;
                    why = "no se pudo leer";
                }
            }
        }
    }
    kfree(rec);
    if (!data) {
        char n2[FS_NAME];
        k_strcpy(n2, name, FS_NAME - 24);
        int l = k_strlen(n2);
        k_strcpy(n2 + l, " (no cargado).txt", FS_NAME - l);
        char msg[160] = "No se pudo abrir este archivo desde la memoria USB: ";
        l = k_strlen(msg);
        k_strcpy(msg + l, why ? why : "sin memoria", (int)sizeof msg - l);
        l = k_strlen(msg);
        k_strcpy(msg + l, ".\n", (int)sizeof msg - l);
        FsNode *n = fs_create(dir, n2, msg, k_strlen(msg));
        if (n)
            n->nosave = 1;
        v->skipped++;
        return;
    }
    data[size] = 0;
    FsNode *n = fs_create(dir, name, 0, 0);
    if (!n) {
        kfree(data);
        return;
    }
    if (n->data)
        kfree(n->data);
    n->data = (char *)data;
    n->size = (int)size;
    n->cap = (int)size + 1;
    n->ro = 0;
    n->nosave = 1;
    v->used += size;
    v->files++;
}

static void walk_dir(Ntfs *v, FsNode *dir, u64 ref, int depth);

static void index_entries(Ntfs *v, FsNode *dir, u8 *p, u8 *end, int depth) {
    while (p + 16 <= end) {
        u16 el = n16(p + 8), kl = n16(p + 10);
        u32 fl = n32(p + 12);
        if (el < 16 || p + el > end)
            break;
        if (fl & 2)
            break;
        if (kl >= 66) {
            u8 *fnm = p + 16;
            int nl = fnm[64], ns = fnm[65];
            u64 child = n64(p) & 0xFFFFFFFFFFFFull;
            if (ns != 2 && child >= 24 && 66 + nl * 2 <= kl) {
                char name[FS_NAME];
                u16_utf8(fnm + 66, nl, name, FS_NAME);
                u32 ff = n32(fnm + 56);
                if (name[0] && name[0] != '$' && !(ff & 0x4)) {
                    if (ff & 0x10000000) {
                        FsNode *sub = fs_find(dir, name);
                        if (!sub)
                            sub = fs_mkdir(dir, name);
                        if (sub) {
                            sub->nosave = 1;
                            walk_dir(v, sub, child, depth + 1);
                        }
                    } else
                        load_file(v, dir, name, child);
                }
            }
        }
        p += el;
    }
}

static void walk_dir(Ntfs *v, FsNode *dir, u64 ref, int depth) {
    if (depth > 16)
        return;
    u8 *rec = kmalloc(v->recsz);
    if (!rec)
        return;
    if (read_rec(v, ref, rec)) {
        kfree(rec);
        return;
    }
    u8 *ir = find_attr(rec, v->recsz, 0x90, 0);
    if (ir && !ir[8]) {
        u8 *val = ir + n16(ir + 20);
        u8 *nh = val + 16;
        index_entries(v, dir, nh + n32(nh), nh + n32(nh + 4), depth);
    }
    u8 *ia = find_attr(rec, v->recsz, 0xA0, 0), *bm = find_attr(rec, v->recsz, 0xB0, 0);
    if (ia && ia[8]) {
        Run r[64];
        int n = attr_runs(ia, r, 64);
        u64 total = n64(ia + 48);
        u8 bits[512];
        u32 nbits = 0;
        if (bm && !bm[8]) {
            nbits = n32(bm + 16) * 8;
            if (nbits > sizeof bits * 8)
                nbits = sizeof bits * 8;
            memcpy(bits, bm + n16(bm + 20), (nbits + 7) / 8);
        }
        u8 *blk = kmalloc(v->idxsz);
        for (u64 i = 0; blk && n > 0 && (i + 1) * v->idxsz <= total && i < 4096; i++) {
            if (bm && (i >= nbits || !(bits[i / 8] & (1 << (i % 8)))))
                continue;
            if (read_runs(v, r, n, i * v->idxsz, v->idxsz, blk))
                break;
            if (blk[0] != 'I' || blk[1] != 'N' || blk[2] != 'D' || blk[3] != 'X' || fixup(blk, v->idxsz))
                continue;
            u8 *nh = blk + 24;
            index_entries(v, dir, nh + n32(nh), nh + n32(nh + 4), depth);
        }
        if (blk)
            kfree(blk);
    }
    kfree(rec);
}

int ntfs_mount_usb(int id, uint32_t part, FsNode *dir, uint64_t budget, char *label, int lmax, int *files) {
    u8 b[512];
    if (usb_disk_read(id, part, 1, b) || b[3] != 'N' || b[4] != 'T' || b[5] != 'F' || b[6] != 'S')
        return -1;
    Ntfs *v = kmalloc(sizeof *v);
    if (!v)
        return -1;
    memset(v, 0, sizeof *v);
    v->id = id;
    v->part = part;
    v->bps = n16(b + 11);
    u32 spc = b[13] > 0x80 ? 1u << (256 - b[13]) : b[13];
    v->cb = v->bps * spc;
    signed char cpr = (signed char)b[64], cpi = (signed char)b[68];
    v->recsz = cpr < 0 ? 1u << -cpr : (u32)cpr * v->cb;
    v->idxsz = cpi < 0 ? 1u << -cpi : (u32)cpi * v->cb;
    u64 mftlcn = n64(b + 48);
    v->budget = budget;
    int r = -1;
    if (v->bps == 512 && v->cb && v->recsz >= 1024 && v->recsz <= 4096 && v->idxsz >= 512 && v->idxsz <= 65536) {
        u8 *rec = kmalloc(v->recsz);
        if (rec && nrd(v, mftlcn * v->cb, v->recsz, rec) == 0 && rec[0] == 'F' && fixup(rec, v->recsz) == 0) {
            u8 *a = find_attr(rec, v->recsz, 0x80, 1);
            if (a && a[8]) {
                u32 l = n32(a + 4), ro = n16(a + 32);
                v->mftrl = (int)(l - ro);
                v->mftruns = kmalloc((size_t)v->mftrl);
                if (v->mftruns) {
                    memcpy(v->mftruns, a + ro, (size_t)v->mftrl);
                    r = 0;
                }
            }
        }
        if (rec)
            kfree(rec);
    }
    if (!r) {
        u8 *rec = kmalloc(v->recsz);
        if (rec && read_rec(v, 3, rec) == 0) {
            u8 *a = find_attr(rec, v->recsz, 0x60, 0);
            if (a && !a[8])
                u16_utf8(a + n16(a + 20), (int)(n32(a + 16) / 2), v->label, sizeof v->label);
        }
        if (rec)
            kfree(rec);
        walk_dir(v, dir, 5, 0);
        if (label)
            k_strcpy(label, v->label, lmax);
        if (files)
            *files = v->files;
        r = v->skipped;
    }
    if (v->mftruns)
        kfree(v->mftruns);
    kfree(v);
    return r;
}
#endif
