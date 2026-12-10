#include "viru.h"
#include "fat.h"
#include "usb.h"
int ntfs_mount_usb(int id, uint32_t part, FsNode *dir, uint64_t budget, char *label, int lmax, int *files);

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef struct {
    FsNode *n, *pn;
    char name[FS_NAME];
    u32 ver, dircl, e1, e2, cl, size;
    int dir, prec, ghost, seen;
} Rec;

#define FCN 64
typedef struct {
    int id, type;
    u32 part, spc, fatoff, datoff, rootsec, rootn, rootclus, nclus, fsz, nfat;
    u8 *fc;
    u32 fcs, fcn;
    int fcok, fcdirty;
    u32 hint;
    u64 budget, used;
    int files, skipped;
    char label[40];
    Rec *rec;
    int nrec, caprec;
    int *hidx;
    int hcap;
    int werr;
    u32 fsinfo, ntfs_part;
    int ntfs;
} Fat;

static int fat_cmp(const void *a, const void *b, int n) {
    const u8 *x = a, *y = b;
    for (int i = 0; i < n; i++)
        if (x[i] != y[i])
            return x[i] - y[i];
    return 0;
}
static inline u16 g16(const u8 *p) {
    return (u16)(p[0] | p[1] << 8);
}
static inline u32 g32(const u8 *p) {
    return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24;
}
static inline u64 g64(const u8 *p) {
    return (u64)g32(p) | (u64)g32(p + 4) << 32;
}
static int rd(Fat *f, u32 lba, u32 n, void *buf) {
    return usb_disk_read(f->id, f->part + lba, n, buf);
}
static int wr(Fat *f, u32 lba, u32 n, const void *buf) {
    if (usb_disk_write(f->id, f->part + lba, n, buf)) {
        f->werr = 1;
        return -1;
    }
    return 0;
}
static int fc_flush(Fat *f) {
    if (!f->fcdirty)
        return 0;
    for (u32 k = 0; k < f->nfat; k++)
        if (wr(f, f->fatoff + k * f->fsz + f->fcs, f->fcn, f->fc))
            return -1;
    f->fcdirty = 0;
    return 0;
}
static int fc_load(Fat *f, u32 s) {
    if (f->fcok && s >= f->fcs && s < f->fcs + f->fcn)
        return 0;
    if (fc_flush(f))
        return -1;
    if (!f->fc && !(f->fc = kmalloc(FCN * 512)))
        return -1;
    u32 base = s - s % FCN, n = FCN;
    if (f->fsz && base + n > f->fsz)
        n = f->fsz - base;
    if (!n || rd(f, f->fatoff + base, n, f->fc)) {
        f->fcok = 0;
        return -1;
    }
    f->fcs = base;
    f->fcn = n;
    f->fcok = 1;
    return 0;
}
static u32 fat_raw(Fat *f, u32 cl, int *ok) {
    u32 off = f->type == 16 ? cl * 2 : cl * 4;
    *ok = fc_load(f, off / 512) == 0;
    if (!*ok)
        return 0;
    const u8 *p = f->fc + (off / 512 - f->fcs) * 512 + off % 512;
    return f->type == 16 ? g16(p) : f->type == 32 ? (g32(p) & 0x0FFFFFFF)
                                                  : g32(p);
}
static u32 fat_next(Fat *f, u32 cl) {
    int ok;
    u32 v = fat_raw(f, cl, &ok);
    if (!ok)
        return 0xFFFFFFFF;
    if (f->type == 16)
        return v >= 0xFFF8 ? 0xFFFFFFFF : v;
    if (f->type == 32)
        return v >= 0x0FFFFFF8 ? 0xFFFFFFFF : v;
    return v;
}
static int fat_set(Fat *f, u32 cl, u32 v) {
    u32 off = f->type == 16 ? cl * 2 : cl * 4;
    if (fc_load(f, off / 512))
        return -1;
    u8 *p = f->fc + (off / 512 - f->fcs) * 512 + off % 512;
    if (f->type == 16) {
        p[0] = (u8)v;
        p[1] = (u8)(v >> 8);
    } else {
        v = (g32(p) & 0xF0000000u) | (v & 0x0FFFFFFFu);
        p[0] = (u8)v;
        p[1] = (u8)(v >> 8);
        p[2] = (u8)(v >> 16);
        p[3] = (u8)(v >> 24);
    }
    f->fcdirty = 1;
    return 0;
}
static u32 clus_lba(Fat *f, u32 cl) {
    return f->datoff + (cl - 2) * f->spc;
}
static int bad_clus(Fat *f, u32 cl) {
    return cl < 2 || cl >= f->nclus + 2;
}
static int read_chain(Fat *f, u32 cl, int contig, u8 *out, u64 len) {
    u64 cb = (u64)f->spc * 512, done = 0;
    int guard = 0;
    while (done < len) {
        if (bad_clus(f, cl) || guard++ > 4000000)
            return -1;
        u32 run = 1;
        u32 nx = contig ? cl + 1 : fat_next(f, cl);
        while ((u64)(run + 1) * cb <= 65536 && done + run * cb < len && nx == cl + run) {
            run++;
            nx = contig ? cl + run : fat_next(f, cl + run - 1);
        }
        u64 want = (u64)run * cb;
        if (want > len - done) {
            u64 secs = (len - done + 511) / 512;
            u8 *tmp = 0;
            if ((len - done) % 512) {
                tmp = kmalloc(secs * 512);
                if (!tmp)
                    return -1;
                if (rd(f, clus_lba(f, cl), (u32)secs, tmp)) {
                    kfree(tmp);
                    return -1;
                }
                memcpy(out + done, tmp, len - done);
                kfree(tmp);
            } else if (rd(f, clus_lba(f, cl), (u32)secs, out + done))
                return -1;
            return 0;
        }
        if (rd(f, clus_lba(f, cl), run * f->spc, out + done))
            return -1;
        done += want;
        cl = nx;
        if (cl == 0xFFFFFFFF && done < len)
            return -1;
    }
    return 0;
}
static u8 *read_dir(Fat *f, u32 cl, int contig, u64 len, u64 *outlen) {
    if (!len) {
        u64 n = 0;
        u32 c = cl;
        while (!bad_clus(f, c) && n < 4096) {
            n++;
            c = fat_next(f, c);
        }
        len = n * f->spc * 512;
    }
    if (!len || len > (8u << 20))
        return 0;
    u8 *b = kmalloc(len);
    if (!b)
        return 0;
    if (read_chain(f, cl, contig, b, len)) {
        kfree(b);
        return 0;
    }
    *outlen = len;
    return b;
}
static int fat_utf8(char *o, int k, int max, u16 c) {
    if (c < 0x80) {
        if (k < max)
            o[k++] = (char)c;
    } else if (c < 0x800) {
        if (k + 1 < max) {
            o[k++] = (char)(0xC0 | (c >> 6));
            o[k++] = (char)(0x80 | (c & 0x3F));
        }
    } else if (k < max)
        o[k++] = '_';
    return k;
}
static void clean_name(char *n) {
    for (char *p = n; *p; p++)
        if (*p == '/' || *p == '\\')
            *p = '_';
}

static int rec_hash(Fat *f, FsNode *n) {
    return (int)(((uintptr_t)n >> 4) * 2654435761u) & (f->hcap - 1);
}
static void rec_rehash(Fat *f) {
    int cap = 1024;
    while (cap < f->nrec * 2 + 2)
        cap <<= 1;
    if (cap != f->hcap) {
        if (f->hidx)
            kfree(f->hidx);
        f->hidx = kmalloc((size_t)cap * sizeof(int));
        f->hcap = f->hidx ? cap : 0;
    }
    if (!f->hidx)
        return;
    for (int i = 0; i < f->hcap; i++)
        f->hidx[i] = -1;
    for (int i = 0; i < f->nrec; i++) {
        if (!f->rec[i].n)
            continue;
        int h = rec_hash(f, f->rec[i].n);
        while (f->hidx[h] >= 0)
            h = (h + 1) & (f->hcap - 1);
        f->hidx[h] = i;
    }
}
static int rec_find(Fat *f, FsNode *n) {
    if (!f->hcap || !n)
        return -1;
    for (int h = rec_hash(f, n), g = 0; g < f->hcap; g++, h = (h + 1) & (f->hcap - 1)) {
        int i = f->hidx[h];
        if (i < 0)
            return -1;
        if (f->rec[i].n == n)
            return i;
    }
    return -1;
}
static int rec_add(Fat *f, FsNode *n, int prec, u32 dircl, u32 e1, u32 e2, u32 cl, u32 size, int dir) {
    if (f->nrec == f->caprec) {
        int nc = f->caprec ? f->caprec * 2 : 256;
        Rec *r = kmalloc((size_t)nc * sizeof(Rec));
        if (!r)
            return -1;
        if (f->rec) {
            memcpy(r, f->rec, (size_t)f->nrec * sizeof(Rec));
            kfree(f->rec);
        }
        f->rec = r;
        f->caprec = nc;
    }
    Rec *r = &f->rec[f->nrec];
    memset(r, 0, sizeof *r);
    r->n = n;
    r->pn = n ? n->parent : 0;
    if (n)
        k_strcpy(r->name, n->name, FS_NAME);
    r->ver = n ? n->ver : 0;
    r->prec = prec;
    r->dircl = dircl;
    r->e1 = e1;
    r->e2 = e2;
    r->cl = cl;
    r->size = size;
    r->dir = dir;
    f->nrec++;
    if (f->nrec * 2 + 2 > f->hcap)
        rec_rehash(f);
    else if (n) {
        int h = rec_hash(f, n);
        while (f->hidx[h] >= 0)
            h = (h + 1) & (f->hcap - 1);
        f->hidx[h] = f->nrec - 1;
    }
    return f->nrec - 1;
}

static void add_file(Fat *f, FsNode *dir, const char *name, u32 cl, int contig, u64 size, int prec, u32 dircl, u32 e1, u32 e2) {
    if (fs_find(dir, name))
        return;
    u64 left = f->budget > f->used ? f->budget - f->used : 0;
    if (size > left || size > (512u << 20)) {
        char n2[FS_NAME];
        k_strcpy(n2, name, FS_NAME - 24);
        int l = k_strlen(n2);
        k_strcpy(n2 + l, " (no cargado).txt", FS_NAME - l);
        const char *msg = "Este archivo es demasiado grande para abrirlo desde la memoria USB en este equipo.\n";
        FsNode *n = fs_create(dir, n2, msg, k_strlen(msg));
        if (n) {
            n->nosave = 1;
            int ri = rec_add(f, n, prec, dircl, e1, e2, cl, (u32)size, 0);
            if (ri >= 0)
                f->rec[ri].ghost = 1;
        }
        f->skipped++;
        return;
    }
    char *buf = kmalloc(size + 1);
    if (!buf)
        return;
    if (size && read_chain(f, cl, contig, (u8 *)buf, size)) {
        kfree(buf);
        f->skipped++;
        return;
    }
    buf[size] = 0;
    FsNode *n = fs_create(dir, name, 0, 0);
    if (!n) {
        kfree(buf);
        return;
    }
    if (n->data)
        kfree(n->data);
    n->data = buf;
    n->size = (int)size;
    n->cap = (int)size + 1;
    n->ro = 0;
    n->nosave = 1;
    rec_add(f, n, prec, dircl, e1, e2, cl, (u32)size, 0);
    f->used += size;
    f->files++;
}
static FsNode *add_dir(FsNode *dir, const char *name) {
    FsNode *n = fs_find(dir, name);
    if (!n)
        n = fs_mkdir(dir, name);
    if (n)
        n->nosave = 1;
    return n;
}

static void walk_fat(Fat *f, FsNode *dir, u32 cl, int depth, int root16, int drec) {
    if (depth > 16)
        return;
    u64 len = 0;
    u8 *b;
    if (root16) {
        len = (u64)f->rootn * 32;
        b = kmalloc(len);
        if (!b)
            return;
        if (rd(f, f->rootsec, (u32)((len + 511) / 512), b)) {
            kfree(b);
            return;
        }
    } else {
        b = read_dir(f, cl, 0, 0, &len);
        if (!b)
            return;
    }
    u16 lfn[260];
    int have_lfn = 0;
    u32 lfn_at = 0;
    for (u64 o = 0; o + 32 <= len; o += 32) {
        u8 *e = b + o;
        if (e[0] == 0)
            break;
        if (e[0] == 0xE5) {
            have_lfn = 0;
            continue;
        }
        u8 at = e[11];
        if (at == 0x0F) {
            int ord = e[0] & 0x3F;
            if (e[0] & 0x40) {
                memset(lfn, 0, sizeof lfn);
                have_lfn = 1;
                lfn_at = (u32)o;
            }
            if (ord < 1 || ord > 20)
                continue;
            static const u8 OFS[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
            for (int i = 0; i < 13; i++)
                lfn[(ord - 1) * 13 + i] = g16(e + OFS[i]);
            continue;
        }
        if (at & 0x08) {
            if (depth == 0 && !f->label[0]) {
                int k = 0;
                for (int i = 0; i < 11; i++)
                    f->label[k++] = (char)e[i];
                while (k && f->label[k - 1] == ' ')
                    k--;
                f->label[k] = 0;
            }
            have_lfn = 0;
            continue;
        }
        char name[FS_NAME];
        int k = 0;
        u32 e1 = have_lfn ? lfn_at : (u32)o;
        if (have_lfn) {
            for (int i = 0; i < 260 && lfn[i] && lfn[i] != 0xFFFF; i++)
                k = fat_utf8(name, k, FS_NAME - 1, lfn[i]);
        } else {
            int lb = e[12] & 0x08, le = e[12] & 0x10;
            for (int i = 0; i < 8 && e[i] != ' '; i++)
                name[k++] = (char)((lb && e[i] >= 'A' && e[i] <= 'Z') ? e[i] + 32 : e[i]);
            if (e[8] != ' ') {
                name[k++] = '.';
                for (int i = 8; i < 11 && e[i] != ' '; i++)
                    name[k++] = (char)((le && e[i] >= 'A' && e[i] <= 'Z') ? e[i] + 32 : e[i]);
            }
        }
        name[k] = 0;
        have_lfn = 0;
        if (!k || !k_strcmp(name, ".") || !k_strcmp(name, "..") || (at & 0x04))
            continue;
        clean_name(name);
        u32 c = (u32)g16(e + 26) | (f->type == 32 ? (u32)g16(e + 20) << 16 : 0);
        u32 dcl = root16 ? 0 : cl;
        if (at & 0x10) {
            FsNode *sub = add_dir(dir, name);
            if (sub) {
                int ri = rec_add(f, sub, drec, dcl, e1, (u32)o, c, 0, 1);
                if (c)
                    walk_fat(f, sub, c, depth + 1, 0, ri);
            }
        } else
            add_file(f, dir, name, c, 0, g32(e + 28), drec, dcl, e1, (u32)o);
    }
    kfree(b);
}

static void walk_exfat(Fat *f, FsNode *dir, u32 cl, int contig, u64 dlen, int depth) {
    if (depth > 16)
        return;
    u64 len = 0;
    u8 *b = read_dir(f, cl, contig, dlen, &len);
    if (!b)
        return;
    for (u64 o = 0; o + 32 <= len; o += 32) {
        u8 *e = b + o;
        if (e[0] == 0)
            break;
        if (e[0] == 0x83 && depth == 0) {
            int n = e[1] > 11 ? 11 : e[1], k = 0;
            for (int i = 0; i < n; i++)
                k = fat_utf8(f->label, k, (int)sizeof f->label - 1, g16(e + 2 + i * 2));
            f->label[k] = 0;
            continue;
        }
        if (e[0] != 0x85)
            continue;
        int sec = e[1];
        u16 attr = g16(e + 4);
        if (o + 32 * (u64)(sec + 1) > len || sec < 2)
            continue;
        u8 *st = e + 32;
        if (st[0] != 0xC0)
            continue;
        int nl = st[3], contig2 = (st[1] & 2) != 0;
        u32 c = g32(st + 20);
        u64 size = g64(st + 24);
        char name[FS_NAME];
        int k = 0, got = 0;
        for (int s = 2; s <= sec && got < nl; s++) {
            u8 *ne = e + 32 * s;
            if (ne[0] != 0xC1)
                break;
            for (int i = 0; i < 15 && got < nl; i++, got++)
                k = fat_utf8(name, k, FS_NAME - 1, g16(ne + 2 + i * 2));
        }
        name[k] = 0;
        o += 32 * (u64)sec;
        if (!k || (attr & 0x04))
            continue;
        clean_name(name);
        if (attr & 0x10) {
            FsNode *sub = add_dir(dir, name);
            if (sub && c && size)
                walk_exfat(f, sub, c, contig2, size, depth + 1);
        } else
            add_file(f, dir, name, c, contig2, size, -1, 0, 0, 0);
    }
    kfree(b);
}

static int probe(Fat *f, u32 lba) {
    u8 b[512];
    f->part = lba;
    if (rd(f, 0, 1, b))
        return -1;
    if (!fat_cmp(b + 3, "EXFAT   ", 8)) {
        if (b[108] != 9)
            return -2;
        f->type = 64;
        f->fatoff = g32(b + 80);
        f->datoff = g32(b + 88);
        f->nclus = g32(b + 92);
        f->rootclus = g32(b + 96);
        f->spc = 1u << b[109];
        f->fsz = g32(b + 84);
        f->nfat = b[110] ? b[110] : 1;
        return 0;
    }
    if (!fat_cmp(b + 3, "NTFS    ", 8)) {
        if (!f->ntfs) {
            f->ntfs = 1;
            f->ntfs_part = lba;
        }
        return -3;
    }
    if (b[510] != 0x55 || b[511] != 0xAA || g16(b + 11) != 512 || !b[13] || !b[16])
        return -1;
    u32 spc = b[13], rsv = g16(b + 14), nf = b[16], rootn = g16(b + 17);
    u32 tot = g16(b + 19) ? g16(b + 19) : g32(b + 32);
    u32 fsz = g16(b + 22) ? g16(b + 22) : g32(b + 36);
    if (!fsz || !tot)
        return -1;
    u32 rootsecs = (rootn * 32 + 511) / 512;
    u32 dat = rsv + nf * fsz + rootsecs;
    if (dat >= tot)
        return -1;
    u32 ncl = (tot - dat) / spc;
    if (ncl < 4085)
        return -4;
    f->type = ncl < 65525 ? 16 : 32;
    f->spc = spc;
    f->fatoff = rsv;
    f->rootsec = rsv + nf * fsz;
    f->rootn = rootn;
    f->datoff = dat;
    f->nclus = ncl;
    f->rootclus = f->type == 32 ? g32(b + 44) : 0;
    f->fsz = fsz;
    f->nfat = nf;
    f->fsinfo = f->type == 32 ? g16(b + 48) : 0;
    f->hint = 2;
    return 0;
}

static void fat_free(Fat *f) {
    if (!f)
        return;
    if (f->fc)
        kfree(f->fc);
    if (f->rec)
        kfree(f->rec);
    if (f->hidx)
        kfree(f->hidx);
    kfree(f);
}
int fat_mount_usb(int id, FsNode *dir, uint64_t budget, char *label, int lmax, int *files, void **handle) {
    Fat *f = kmalloc(sizeof *f);
    if (!f)
        return -1;
    memset(f, 0, sizeof *f);
    f->id = id;
    f->budget = budget;
    int r = probe(f, 0);
    if (r == -1) {
        u8 b[512];
        if (usb_disk_read(id, 0, 1, b) == 0 && b[510] == 0x55 && b[511] == 0xAA) {
            if (b[0x1BE + 4] == 0xEE) {
                u8 h[512];
                if (usb_disk_read(id, 1, 1, h) == 0 && !fat_cmp(h, "EFI PART", 8)) {
                    u32 pe = (u32)g64(h + 72), n = g32(h + 80), es = g32(h + 84);
                    u8 *pb = kmalloc(512);
                    for (u32 i = 0; pb && i < n && i < 16 && r; i++) {
                        if (usb_disk_read(id, pe + (i * es) / 512, 1, pb))
                            break;
                        u8 *ent = pb + (i * es) % 512;
                        u32 st = (u32)g64(ent + 32);
                        if (st && g64(ent) | g64(ent + 8))
                            r = probe(f, st);
                    }
                    if (pb)
                        kfree(pb);
                }
            } else
                for (int i = 0; i < 4 && r; i++) {
                    u8 *pe = b + 0x1BE + i * 16;
                    u32 st = g32(pe + 8);
                    if (pe[4] && st)
                        r = probe(f, st);
                }
        }
    }
    if (r && f->ntfs) {
        u32 np = f->ntfs_part;
        fat_free(f);
        if (handle)
            *handle = 0;
        int nr = ntfs_mount_usb(id, np, dir, budget, label, lmax, files);
        return nr < 0 ? -3 : nr;
    }
    if (r) {
        fat_free(f);
        return -2;
    }
    f->fcok = 0;
    rec_add(f, dir, -1, 0, 0, 0, f->type == 32 ? f->rootclus : 0, 0, 1);
    if (f->type == 64)
        walk_exfat(f, dir, f->rootclus, 0, 0, 0);
    else if (f->type == 32)
        walk_fat(f, dir, f->rootclus, 0, 0, 0);
    else
        walk_fat(f, dir, 0, 0, 1, 0);
    if (label)
        k_strcpy(label, f->label, lmax);
    if (files)
        *files = f->files;
    int sk = f->skipped;
    if (handle)
        *handle = f;
    else
        fat_free(f);
    return sk;
}

/* ---------------- escritura FAT16/FAT32 ---------------- */

static u32 clus_bytes(Fat *f) {
    return f->spc * 512;
}
static u32 eoc(Fat *f) {
    return f->type == 16 ? 0xFFFF : 0x0FFFFFFF;
}
static void free_chain(Fat *f, u32 cl) {
    for (int g = 0; !bad_clus(f, cl) && g < 4000000; g++) {
        u32 nx = fat_next(f, cl);
        fat_set(f, cl, 0);
        cl = nx;
    }
}
static int alloc_chain(Fat *f, u32 n, u32 *first) {
    u32 prev = 0, fst = 0, got = 0, c = f->hint < 2 ? 2 : f->hint;
    for (u32 scanned = 0; got < n && scanned < f->nclus; scanned++, c++) {
        if (c >= f->nclus + 2)
            c = 2;
        int ok;
        u32 v = fat_raw(f, c, &ok);
        if (!ok)
            break;
        if (v)
            continue;
        if (fat_set(f, c, eoc(f)))
            break;
        if (prev)
            fat_set(f, prev, c);
        else
            fst = c;
        prev = c;
        got++;
    }
    if (got < n) {
        if (fst)
            free_chain(f, fst);
        return -1;
    }
    f->hint = c;
    *first = fst;
    return 0;
}
static int write_chain(Fat *f, u32 cl, const u8 *data, u32 len) {
    u32 cb = clus_bytes(f), done = 0;
    u8 *tmp = 0;
    while (done < len) {
        if (bad_clus(f, cl))
            return -1;
        u32 run = 1, nx = fat_next(f, cl);
        while ((run + 1) * cb <= 65536 && done + (run + 1) * cb <= len && nx == cl + run) {
            run++;
            nx = fat_next(f, cl + run - 1);
        }
        if (done + run * cb <= len) {
            if (wr(f, clus_lba(f, cl), run * f->spc, data + done))
                return -1;
            done += run * cb;
        } else {
            if (!tmp && !(tmp = kmalloc(cb)))
                return -1;
            memset(tmp, 0, cb);
            memcpy(tmp, data + done, len - done);
            int r = wr(f, clus_lba(f, cl), f->spc, tmp);
            kfree(tmp);
            return r;
        }
        cl = nx;
    }
    if (tmp)
        kfree(tmp);
    return 0;
}
static int zero_clus(Fat *f, u32 cl) {
    u8 *z = kmalloc(clus_bytes(f));
    if (!z)
        return -1;
    memset(z, 0, clus_bytes(f));
    int r = wr(f, clus_lba(f, cl), f->spc, z);
    kfree(z);
    return r;
}
static u32 dir_len(Fat *f, u32 dircl) {
    if (!dircl)
        return f->rootn * 32;
    u32 n = 0;
    for (u32 c = dircl; !bad_clus(f, c) && n < 65536; c = fat_next(f, c))
        n++;
    return n * clus_bytes(f);
}
static int dir_lba(Fat *f, u32 dircl, u32 off, u32 *lba) {
    if (!dircl) {
        *lba = f->rootsec + off / 512;
        return 0;
    }
    u32 cb = clus_bytes(f), c = dircl;
    for (u32 i = off / cb; i; i--) {
        c = fat_next(f, c);
        if (bad_clus(f, c))
            return -1;
    }
    *lba = clus_lba(f, c) + (off % cb) / 512;
    return 0;
}
static int ent_io(Fat *f, u32 dircl, u32 off, u8 *e, int write) {
    u8 sec[512];
    u32 lba;
    if (dir_lba(f, dircl, off, &lba) || rd(f, lba, 1, sec))
        return -1;
    if (!write) {
        memcpy(e, sec + off % 512, 32);
        return 0;
    }
    memcpy(sec + off % 512, e, 32);
    return wr(f, lba, 1, sec);
}
static u8 lfn_sum(const u8 *sn) {
    u8 sum = 0;
    for (int i = 0; i < 11; i++)
        sum = (u8)(((sum & 1) << 7) + (sum >> 1) + sn[i]);
    return sum;
}
static int to_utf16(const char *s, u16 *o, int max) {
    int k = 0;
    const u8 *p = (const u8 *)s;
    while (*p && k < max) {
        u32 c = *p++;
        if (c >= 0xC0 && c < 0xE0 && (*p & 0xC0) == 0x80)
            c = ((c & 0x1F) << 6) | (*p++ & 0x3F);
        else if (c >= 0xE0 && c < 0xF0 && (p[0] & 0xC0) == 0x80 && (p[1] & 0xC0) == 0x80) {
            c = ((c & 0x0F) << 12) | ((u32)(p[0] & 0x3F) << 6) | (p[1] & 0x3F);
            p += 2;
        } else if (c >= 0x80)
            c = '_';
        o[k++] = (u16)c;
    }
    return k;
}
static void short_name(Fat *f, u32 dircl, const char *name, u8 *sn) {
    char base[9], ext[4];
    int bl = 0, el = 0;
    const char *dot = 0;
    for (const char *p = name; *p; p++)
        if (*p == '.')
            dot = p;
    if (dot == name)
        dot = 0;
    for (const char *p = name; *p && p != dot && bl < 6; p++) {
        char c = *p;
        if (c == ' ' || c == '.')
            continue;
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 32);
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
            c = '_';
        base[bl++] = c;
    }
    if (!bl)
        base[bl++] = 'A';
    if (dot)
        for (const char *p = dot + 1; *p && el < 3; p++) {
            char c = *p;
            if (c >= 'a' && c <= 'z')
                c = (char)(c - 32);
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')))
                c = '_';
            ext[el++] = c;
        }
    u32 len = dir_len(f, dircl);
    u8 *d = 0;
    if (len && len <= (4u << 20) && (d = kmalloc(len))) {
        u32 got = 0;
        for (u32 o = 0; o < len; o += 512) {
            u32 lba;
            if (dir_lba(f, dircl, o, &lba) || rd(f, lba, 1, d + o))
                break;
            got = o + 512;
        }
        len = got;
    } else
        len = 0;
    for (int n = 1; n < 100000; n++) {
        char num[8];
        int nl = 0;
        for (int v = n; v; v /= 10)
            num[nl++] = (char)('0' + v % 10);
        int keep = bl;
        if (keep + 1 + nl > 8)
            keep = 8 - 1 - nl;
        memset(sn, ' ', 11);
        int k = 0;
        for (int i = 0; i < keep; i++)
            sn[k++] = (u8)base[i];
        sn[k++] = '~';
        while (nl)
            sn[k++] = (u8)num[--nl];
        for (int i = 0; i < el; i++)
            sn[8 + i] = (u8)ext[i];
        int clash = 0;
        for (u32 o = 0; d && o + 32 <= len && !clash; o += 32) {
            if (d[o] == 0)
                break;
            if (d[o] != 0xE5 && d[o + 11] != 0x0F && !fat_cmp(d + o, sn, 11))
                clash = 1;
        }
        if (!clash)
            break;
    }
    if (d)
        kfree(d);
}
static int find_slots(Fat *f, u32 dircl, int k, u32 *off) {
    u32 len = dir_len(f, dircl), run = 0, start = 0, end0 = len;
    u8 e[32];
    for (u32 o = 0; o + 32 <= len; o += 32) {
        if (ent_io(f, dircl, o, e, 0))
            return -1;
        if (e[0] == 0 && end0 == len)
            end0 = o;
        if (e[0] == 0 || e[0] == 0xE5) {
            if (!run)
                start = o;
            if (++run >= (u32)k) {
                *off = start;
                return 0;
            }
        } else
            run = 0;
    }
    if (!dircl)
        return -1;
    u32 last = dircl;
    for (u32 c = dircl; !bad_clus(f, c); c = fat_next(f, c))
        last = c;
    u32 nc;
    if (alloc_chain(f, 1, &nc) || zero_clus(f, nc))
        return -1;
    fat_set(f, last, nc);
    for (u32 o = end0; o + 32 <= len; o += 32) {
        if (ent_io(f, dircl, o, e, 0))
            return -1;
        if (e[0] == 0) {
            memset(e, 0, 32);
            e[0] = 0xE5;
            ent_io(f, dircl, o, e, 1);
        }
    }
    *off = len;
    return 0;
}
static void put_short(u8 *e, const u8 *sn, int dir, u32 cl, u32 size, int fat32) {
    memset(e, 0, 32);
    memcpy(e, sn, 11);
    e[11] = dir ? 0x10 : 0x20;
    u16 dt = (u16)(((2026 - 1980) << 9) | (12 << 5) | 1), tm = (u16)(12 << 11);
    e[14] = e[22] = (u8)tm;
    e[15] = e[23] = (u8)(tm >> 8);
    e[16] = e[18] = e[24] = (u8)dt;
    e[17] = e[19] = e[25] = (u8)(dt >> 8);
    if (fat32) {
        e[20] = (u8)(cl >> 16);
        e[21] = (u8)(cl >> 24);
    }
    e[26] = (u8)cl;
    e[27] = (u8)(cl >> 8);
    e[28] = (u8)size;
    e[29] = (u8)(size >> 8);
    e[30] = (u8)(size >> 16);
    e[31] = (u8)(size >> 24);
}
static int new_entry(Fat *f, int prec, FsNode *n);
static int write_data(Fat *f, FsNode *n, u32 *cl) {
    *cl = 0;
    if (n->dir || n->size <= 0)
        return 0;
    u32 cb = clus_bytes(f), nc = ((u32)n->size + cb - 1) / cb;
    if (alloc_chain(f, nc, cl))
        return -2;
    return write_chain(f, *cl, (const u8 *)n->data, (u32)n->size);
}
static int new_entry(Fat *f, int prec, FsNode *n) {
    Rec *pr = &f->rec[prec];
    u32 dircl = pr->cl;
    u32 cl = 0;
    int r;
    if (n->dir) {
        if (alloc_chain(f, 1, &cl) || zero_clus(f, cl))
            return -2;
    } else if ((r = write_data(f, n, &cl)))
        return r;
    u16 u[260];
    int ul = to_utf16(n->name, u, 255);
    int nl = (ul + 12) / 13;
    u8 sn[11];
    short_name(f, dircl, n->name, sn);
    u32 off;
    if (find_slots(f, dircl, nl + 1, &off)) {
        if (cl)
            free_chain(f, cl);
        return -3;
    }
    u8 sum = lfn_sum(sn), e[32];
    static const u8 OFS[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    for (int i = 0; i < nl; i++) {
        int ord = nl - i;
        memset(e, 0, 32);
        e[0] = (u8)(ord | (i == 0 ? 0x40 : 0));
        e[11] = 0x0F;
        e[13] = sum;
        for (int j = 0; j < 13; j++) {
            int ci = (ord - 1) * 13 + j;
            u16 ch = ci < ul ? u[ci] : ci == ul ? 0
                                                : 0xFFFF;
            e[OFS[j]] = (u8)ch;
            e[OFS[j] + 1] = (u8)(ch >> 8);
        }
        if (ent_io(f, dircl, off + (u32)i * 32, e, 1))
            return -1;
    }
    u32 so = off + (u32)nl * 32;
    put_short(e, sn, n->dir, cl, n->dir ? 0 : (u32)n->size, f->type == 32);
    if (ent_io(f, dircl, so, e, 1))
        return -1;
    if (n->dir) {
        u8 dot[11] = {'.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
        put_short(e, dot, 1, cl, 0, f->type == 32);
        ent_io(f, cl, 0, e, 1);
        dot[1] = '.';
        u32 pc = prec == 0 ? 0 : pr->cl;
        put_short(e, dot, 1, pc, 0, f->type == 32);
        ent_io(f, cl, 32, e, 1);
    }
    int ri = rec_add(f, n, prec, dircl, off, so, cl, n->dir ? 0 : (u32)n->size, n->dir);
    if (ri < 0)
        return -1;
    f->rec[ri].seen = 1;
    if (n->dir)
        for (FsNode *c = n->child; c; c = c->next)
            if ((r = new_entry(f, ri, c)))
                return r;
    return 0;
}
static void mark_seen(Fat *f, FsNode *d, int *diff) {
    for (FsNode *c = d->child; c; c = c->next) {
        int ri = rec_find(f, c);
        if (ri < 0) {
            (*diff)++;
            continue;
        }
        Rec *r = &f->rec[ri];
        if (r->pn != c->parent || k_strcmp(r->name, c->name) || r->dir != c->dir) {
            (*diff)++;
            continue;
        }
        r->seen = 1;
        if (!r->dir && !r->ghost && c->ver != r->ver)
            (*diff)++;
        if (c->dir)
            mark_seen(f, c, diff);
    }
}
static int rec_gone(Fat *f, int i) {
    for (int p = f->rec[i].prec; p > 0; p = f->rec[p].prec)
        if (!f->rec[p].seen)
            return 0;
    return 1;
}
static int apply(Fat *f, FsNode *d, int drec) {
    int r;
    for (FsNode *c = d->child; c; c = c->next) {
        int ri = rec_find(f, c);
        Rec *x = ri >= 0 ? &f->rec[ri] : 0;
        if (!x || !x->seen) {
            if ((r = new_entry(f, drec, c)))
                return r;
            continue;
        }
        if (x->ghost)
            continue;
        if (!x->dir && c->ver != x->ver) {
            u32 cl;
            if (x->cl)
                free_chain(f, x->cl);
            x->cl = 0;
            if ((r = write_data(f, c, &cl)))
                return r;
            u8 e[32];
            if (ent_io(f, x->dircl, x->e2, e, 0))
                return -1;
            e[20] = f->type == 32 ? (u8)(cl >> 16) : 0;
            e[21] = f->type == 32 ? (u8)(cl >> 24) : 0;
            e[26] = (u8)cl;
            e[27] = (u8)(cl >> 8);
            u32 sz = (u32)c->size;
            e[28] = (u8)sz;
            e[29] = (u8)(sz >> 8);
            e[30] = (u8)(sz >> 16);
            e[31] = (u8)(sz >> 24);
            if (ent_io(f, x->dircl, x->e2, e, 1))
                return -1;
            x = &f->rec[ri];
            x->cl = cl;
            x->size = sz;
            x->ver = c->ver;
        }
        if (c->dir && (r = apply(f, c, ri)))
            return r;
    }
    return 0;
}
static int fat_sync(Fat *f, FsNode *root) {
    for (int i = 1; i < f->nrec; i++)
        f->rec[i].seen = 0;
    int diff = 0;
    mark_seen(f, root, &diff);
    for (int i = 1; i < f->nrec; i++)
        if (f->rec[i].n && !f->rec[i].seen)
            diff++;
    if (!diff)
        return 0;
    if (f->type == 64)
        return -10;
    f->werr = 0;
    if (f->type == 32 && f->fsinfo) {
        u8 b[512];
        if (rd(f, f->fsinfo, 1, b) == 0 && g32(b) == 0x41615252) {
            memset(b + 488, 0xFF, 8);
            wr(f, f->fsinfo, 1, b);
        }
    }
    for (int i = 1; i < f->nrec; i++) {
        Rec *x = &f->rec[i];
        if (!x->n || x->seen)
            continue;
        if (rec_gone(f, i) && !x->ghost) {
            u8 e[32];
            for (u32 o = x->e1; o <= x->e2; o += 32)
                if (ent_io(f, x->dircl, o, e, 0) == 0) {
                    e[0] = 0xE5;
                    ent_io(f, x->dircl, o, e, 1);
                }
        }
        if (x->cl && !x->ghost)
            free_chain(f, x->cl);
        x->n = 0;
    }
    rec_rehash(f);
    int r = apply(f, root, 0);
    if (fc_flush(f) && !r)
        r = -1;
    if (f->werr && !r)
        r = -1;
    return r ? r : 1;
}

void (*usb_unmount_hook)(FsNode *d);
static uint32_t seen_gen;
static int m_id[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
static FsNode *m_dir[8];
static Fat *m_fat[8];
static uint32_t m_seen[8];
static int m_warn[8];

int usb_storage_sync(char *msg, int max) {
    uint32_t g = usb_disk_gen();
    if (g == seen_gen)
        return 0;
    seen_gen = g;
    int ev = 0;
    if (msg && max)
        msg[0] = 0;
    for (int k = 0; k < 8; k++) {
        if (m_id[k] < 0)
            continue;
        int alive = 0;
        for (int i = 0; i < usb_disk_count(); i++)
            if (usb_disk_id(i) == m_id[k])
                alive = 1;
        if (alive)
            continue;
        if (m_dir[k]) {
            if (usb_unmount_hook)
                usb_unmount_hook(m_dir[k]);
            fs_remove(m_dir[k]);
        }
        fat_free(m_fat[k]);
        m_fat[k] = 0;
        m_dir[k] = 0;
        m_id[k] = -1;
        if (msg)
            k_strcpy(msg, "Memoria USB retirada", max);
        ev = 1;
    }
    for (int i = 0; i < usb_disk_count(); i++) {
        int id = usb_disk_id(i), have = 0, slot = -1;
        for (int k = 0; k < 8; k++) {
            if (m_id[k] == id)
                have = 1;
            if (m_id[k] < 0 && slot < 0)
                slot = k;
        }
        if (have || slot < 0)
            continue;
        FsNode *root = fs_find(fs_root(), "USB");
        if (!root)
            root = fs_mkdir(fs_root(), "USB");
        if (!root)
            return ev;
        root->nosave = 1;
        char nm[64] = "Memoria USB";
        FsNode *tmp = fs_mkdir(root, ".montando");
        if (!tmp)
            tmp = fs_find(root, ".montando");
        if (!tmp)
            return ev;
        tmp->nosave = 1;
        char label[40];
        int files = 0;
        uint64_t budget = (uint64_t)kram_kb() * 1024 / 4;
        void *hd = 0;
        int r = fat_mount_usb(id, tmp, budget, label, sizeof label, &files, &hd);
        m_id[slot] = id;
        if (r < 0) {
            fs_remove(tmp);
            m_dir[slot] = 0;
            if (msg)
                k_strcpy(msg, r == -3 ? "No se pudo leer la memoria USB NTFS" : "Memoria USB conectada, pero su formato no se reconoce", max);
            ev = 1;
            continue;
        }
        if (label[0])
            k_strcpy(nm, label, sizeof nm);
        char final[64];
        k_strcpy(final, nm, sizeof final);
        for (int n = 2; fs_find(root, final) && n < 9; n++) {
            k_strcpy(final, nm, sizeof final - 4);
            int l = k_strlen(final);
            final[l] = ' ';
            final[l + 1] = (char)('0' + n);
            final[l + 2] = 0;
        }
        fs_rename(tmp, final);
        m_dir[slot] = tmp;
        m_fat[slot] = hd;
        m_seen[slot] = fs_gen();
        m_warn[slot] = 0;
        if (msg) {
            k_strcpy(msg, "Memoria USB conectada: ", max);
            int l = k_strlen(msg);
            k_strcpy(msg + l, final, max - l);
            if (!hd) {
                l = k_strlen(msg);
                k_strcpy(msg + l, " (NTFS: solo lectura)", max - l);
            }
        }
        ev = 1;
    }
    return ev;
}

int usb_storage_flush(char *msg, int max, int force) {
    static uint32_t last_gen, quiet_t;
    uint32_t g = fs_gen(), t = kticks();
    if (msg && max)
        msg[0] = 0;
    if (g != last_gen) {
        last_gen = g;
        quiet_t = t;
        if (!force)
            return 0;
    }
    if (!force && (int)(t - quiet_t) < 150)
        return 0;
    int ev = 0;
    for (int k = 0; k < 8; k++) {
        if (!m_fat[k] || !m_dir[k] || m_seen[k] == g)
            continue;
        m_seen[k] = g;
        int r = fat_sync(m_fat[k], m_dir[k]);
        if (r == 0)
            continue;
        if (r == -10) {
            if (!m_warn[k] && msg)
                k_strcpy(msg, "Esta memoria USB está en exFAT: se puede leer, pero los cambios no se guardan en ella", max);
            m_warn[k] = 1;
            ev = 1;
        } else if (r < 0) {
            if (msg)
                k_strcpy(msg, r == -2 ? "La memoria USB está llena: no se guardaron todos los cambios" : "No se pudieron guardar los cambios en la memoria USB", max);
            ev = 1;
        } else if (msg) {
            k_strcpy(msg, "Cambios guardados en la memoria USB", max);
            ev = 1;
        }
    }
    return ev;
}
