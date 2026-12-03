#include "viru.h"
#include "hda.h"
#include "disk.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#ifdef HOSTNET
int hda_init(void) {
    return -1;
}
int hda_ready(void) {
    return 0;
}
void hda_chime(int k) {
    (void)k;
}
int hda_chime_busy(void) {
    return 0;
}
int hda_write(const uint8_t *p, int n) {
    (void)p;
    return n;
}
void hda_poll(void) {}
int hda_cmd(char *l) {
    (void)l;
    return 0;
}
int hda_volume(void) {
    return 80;
}
void hda_set_volume(int v) {
    (void)v;
}
const char *hda_desc(void) {
    return "sin tarjeta de sonido";
}
#else
static inline void o32(u16 p, u32 v) {
    __asm__ volatile("outl %0,%1" ::"a"(v), "Nd"(p));
}
static inline u32 i32(u16 p) {
    u32 v;
    __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p));
    return v;
}
static u32 pci_rd(int b, int d, int f, int r) {
    o32(0xCF8, 0x80000000u | ((u32)b << 16) | ((u32)d << 11) | ((u32)f << 8) | (u32)(r & 0xFC));
    return i32(0xCFC);
}
static void pci_wr(int b, int d, int f, int r, u32 v) {
    o32(0xCF8, 0x80000000u | ((u32)b << 16) | ((u32)d << 11) | ((u32)f << 8) | (u32)(r & 0xFC));
    o32(0xCFC, v);
}
static void hsleep(int ms) {
    u32 t = kticks();
    int n = (ms + 9) / 10 + 1;
    while ((int)(kticks() - t) < n)
        __asm__ volatile("pause");
}

#define RING (128 * 1024)
#define MAXFILL (24 * 1024)
#define LEAD (6 * 1024)
static u8 ring[RING] __attribute__((aligned(4096)));
static struct BDE {
    u64 addr;
    u32 len;
    u32 ioc;
} bdl[4] __attribute__((aligned(128)));
static u32 corb[256] __attribute__((aligned(1024)));
static u64 rirb[256] __attribute__((aligned(2048)));
static volatile u8 *hb;
static int h_ok, h_cad = -1, h_afg, sd, corb_n, rirb_n, corb_wp, rirb_rp, use_imm, h_vol = 80, h_ndac, h_npin;
static u64 h_wr, h_rd;
static u32 h_last;
static u16 h_ven, h_dev;
static u32 h_cvid;
static char h_info[120];

static u32 v_t0;
static u64 v_wr;

static u8 r8(int o) {
    return hb[o];
}
static u16 r16(int o) {
    return *(volatile u16 *)(hb + o);
}
static u32 r32(int o) {
    return *(volatile u32 *)(hb + o);
}
static void w8(int o, u8 v) {
    hb[o] = v;
}
static void w16(int o, u16 v) {
    *(volatile u16 *)(hb + o) = v;
}
static void w32(int o, u32 v) {
    *(volatile u32 *)(hb + o) = v;
}
static int wait8(int o, u8 m, u8 want, int ms) {
    u32 t = kticks();
    while ((r8(o) & m) != want) {
        if ((int)(kticks() - t) > ms / 10 + 2)
            return -1;
        __asm__ volatile("pause");
    }
    return 0;
}

static int send_raw(u32 v, u32 *res) {
    if (use_imm) {
        u32 t = kticks();
        while (r16(0x68) & 1) {
            if ((int)(kticks() - t) > 3)
                return -1;
        }
        w16(0x68, 2);
        w32(0x60, v);
        w16(0x68, 1);
        t = kticks();
        while (!(r16(0x68) & 2)) {
            if ((int)(kticks() - t) > 3)
                return -1;
            __asm__ volatile("pause");
        }
        *res = r32(0x64);
        w16(0x68, 2);
        return 0;
    }
    corb_wp = (corb_wp + 1) % corb_n;
    corb[corb_wp] = v;
    __asm__ volatile("" ::: "memory");
    w16(0x48, (u16)corb_wp);
    u32 t = kticks();
    for (;;) {
        int wp = r16(0x58) & 0xFF;
        while (wp != rirb_rp) {
            rirb_rp = (rirb_rp + 1) % rirb_n;
            u64 e = rirb[rirb_rp];
            w8(0x5D, 5);
            if ((e >> 32) & 0x10)
                continue;
            *res = (u32)e;
            return 0;
        }
        if (r8(0x5D) & 5)
            w8(0x5D, 5);
        if ((int)(kticks() - t) > 3)
            return -1;
        __asm__ volatile("pause");
    }
}
static u32 verb(int nid, u32 v, u32 pl) {
    u32 c = ((u32)h_cad << 28) | ((u32)(nid & 0x7F) << 20);
    if (v < 0x10)
        c |= (v << 16) | (pl & 0xFFFF);
    else
        c |= (v << 8) | (pl & 0xFF);
    u32 r = 0;
    if (send_raw(c, &r))
        return 0xFFFFFFFFu;
    return r;
}
static u32 param(int nid, int p) {
    return verb(nid, 0xF00, (u32)p);
}

#define MAXN 128
static u32 wcap[MAXN];
static u8 wtype[MAXN];
static int w0, wn;
static u32 afg_ocap, afg_icap;
static u8 conn[MAXN][16];
static u8 nconn[MAXN];
static u8 used[MAXN];
static int wt(int n) {
    return (n >= w0 && n < w0 + wn) ? wtype[n] : -1;
}
static void read_conns(int n) {
    u32 l = param(n, 0x0E);
    int cnt = (int)(l & 0x7F), lng = (int)((l >> 7) & 1), k = 0, prev = 0;
    if (l == 0xFFFFFFFFu)
        cnt = 0;
    for (int i = 0; i < cnt && k < 16;) {
        u32 r = verb(n, 0xF02, (u32)i);
        for (int j = 0; j < (lng ? 2 : 4) && i < cnt && k < 16; j++, i++) {
            int e = lng ? (int)((r >> (16 * j)) & 0xFFFF) : (int)((r >> (8 * j)) & 0xFF);
            int rng = lng ? (e & 0x8000) : (e & 0x80);
            int id = lng ? (e & 0x7FFF) : (e & 0x7F);
            if (rng && prev)
                for (int q = prev + 1; q <= id && k < 16; q++)
                    conn[n][k++] = (u8)q;
            else
                conn[n][k++] = (u8)id;
            prev = id;
        }
    }
    nconn[n] = (u8)k;
}
static void amp_out(int n) {
    if (!(wcap[n] & 4))
        return;
    u32 c = (wcap[n] & 8) ? param(n, 0x12) : afg_ocap;
    int g = (int)(c & 0x7F);
    if (!g)
        g = (int)((c >> 8) & 0x7F);
    verb(n, 0x3, 0xB000u | (u32)g);
}
static void amp_in(int n, int idx) {
    if (!(wcap[n] & 2))
        return;
    u32 c = (wcap[n] & 8) ? param(n, 0x0D) : afg_icap;
    int g = (int)(c & 0x7F);
    if (!g)
        g = (int)((c >> 8) & 0x7F) * 3 / 4;
    verb(n, 0x3, 0x7000u | ((u32)idx << 8) | (u32)g);
}
static void set_dac(int n) {
    if (used[n])
        return;
    used[n] = 1;
    h_ndac++;
    verb(n, 0x705, 0);
    verb(n, 0x706, (1u << 4) | 0);
    verb(n, 0x2, 0x0011);
    amp_out(n);
}
static int path(int n, int depth) {
    if (depth > 5)
        return 0;
    for (int i = 0; i < nconn[n]; i++) {
        int c = conn[n][i], t = wt(c);
        int ok = 0;
        if (t == 0)
            ok = 1;
        else if ((t == 2 || t == 3) && path(c, depth + 1))
            ok = 1;
        if (!ok)
            continue;
        if (wt(n) == 2)
            amp_in(n, i);
        else if (nconn[n] > 1)
            verb(n, 0x701, (u32)i);
        if (t == 0)
            set_dac(c);
        else {
            verb(c, 0x705, 0);
            amp_out(c);
        }
        return 1;
    }
    return 0;
}

static int codec_setup(void) {
    u32 vid = param(0, 0x00);
    if (vid == 0xFFFFFFFFu || !vid)
        return -1;
    h_cvid = vid;
    u32 sub = param(0, 0x04);
    int s = (int)((sub >> 16) & 0xFF), c = (int)(sub & 0xFF);
    h_afg = 0;
    for (int n = s; n < s + c; n++)
        if ((param(n, 0x05) & 0xFF) == 1) {
            h_afg = n;
            break;
        }
    if (!h_afg)
        return -2;
    verb(h_afg, 0x705, 0);
    hsleep(20);
    afg_ocap = param(h_afg, 0x12);
    afg_icap = param(h_afg, 0x0D);
    sub = param(h_afg, 0x04);
    w0 = (int)((sub >> 16) & 0xFF);
    wn = (int)(sub & 0xFF);
    if (w0 + wn > MAXN)
        wn = MAXN - w0;
    for (int n = w0; n < w0 + wn; n++) {
        wcap[n] = param(n, 0x09);
        wtype[n] = (u8)((wcap[n] >> 20) & 0xF);
        used[n] = 0;
        nconn[n] = 0;
        if (wcap[n] & (1u << 10))
            verb(n, 0x705, 0);
        if (wcap[n] & (1u << 8))
            read_conns(n);
    }
    h_npin = 0;
    h_ndac = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int n = w0; n < w0 + wn; n++) {
            if (wtype[n] != 4)
                continue;
            u32 cfg = verb(n, 0xF1C, 0), pc = param(n, 0x0C);
            int con = (int)(cfg >> 30), dev = (int)((cfg >> 20) & 0xF);
            if (!(pc & 0x10) || con == 1)
                continue;
            if (dev != 0 && dev != 1 && dev != 2)
                continue;
            if ((pass == 0) != (con != 0 || dev != 0))
                continue;
            if (!path(n, 0))
                continue;
            verb(n, 0x707, 0x40u | (dev == 2 ? 0x80u : 0));
            if (pc & (1u << 16))
                verb(n, 0x70C, 2);
            amp_out(n);
            h_npin++;
        }
    if (!h_ndac) {
        for (int n = w0; n < w0 + wn; n++)
            if (wtype[n] == 0) {
                set_dac(n);
                break;
            }
    }
    return h_ndac ? 0 : -3;
}

static int ctrl_reset(void) {
    w32(0x08, r32(0x08) & ~1u);
    if (wait8(0x08, 1, 0, 100))
        return -1;
    hsleep(2);
    w32(0x08, r32(0x08) | 1u);
    if (wait8(0x08, 1, 1, 100))
        return -2;
    hsleep(30);
    return 0;
}
static void rings_setup(void) {
    w8(0x4C, 0);
    w8(0x5C, 0);
    wait8(0x4C, 2, 0, 20);
    wait8(0x5C, 2, 0, 20);
    u8 cs = r8(0x4E);
    int csz = (cs & 0x40) ? 2 : (cs & 0x20) ? 1
                                            : 0;
    w8(0x4E, (u8)((cs & ~3) | csz));
    corb_n = csz == 2 ? 256 : csz == 1 ? 16
                                       : 2;
    u8 rs = r8(0x5E);
    int rsz = (rs & 0x40) ? 2 : (rs & 0x20) ? 1
                                            : 0;
    w8(0x5E, (u8)((rs & ~3) | rsz));
    rirb_n = rsz == 2 ? 256 : rsz == 1 ? 16
                                       : 2;
    u64 ca = (u64)(uintptr_t)corb, ra = (u64)(uintptr_t)rirb;
    w32(0x40, (u32)ca);
    w32(0x44, (u32)(ca >> 32));
    w32(0x50, (u32)ra);
    w32(0x54, (u32)(ra >> 32));
    w16(0x4A, 0x8000);
    {
        u32 t = kticks();
        while (!(r16(0x4A) & 0x8000) && (int)(kticks() - t) < 3)
            ;
    }
    w16(0x4A, 0);
    {
        u32 t = kticks();
        while ((r16(0x4A) & 0x8000) && (int)(kticks() - t) < 3)
            ;
    }
    w16(0x48, 0);
    corb_wp = 0;
    w16(0x58, 0x8000);
    rirb_rp = 0;
    w16(0x5A, 0xFF);
    w8(0x5D, 5);
    w8(0x4C, 2);
    w8(0x5C, 2);
    hsleep(2);
}
static int stream_setup(void) {
    u16 gcap = r16(0x00);
    int iss = (gcap >> 8) & 0xF, oss = (gcap >> 12) & 0xF;
    if (!oss)
        return -1;
    sd = 0x80 + iss * 0x20;
    w8(sd, (u8)(r8(sd) & ~2));
    hsleep(2);
    w8(sd, (u8)(r8(sd) | 1));
    wait8(sd, 1, 1, 50);
    hsleep(1);
    w8(sd, (u8)(r8(sd) & ~1));
    wait8(sd, 1, 0, 50);
    memset(ring, 0, RING);
    u64 ra = (u64)(uintptr_t)ring;
    bdl[0].addr = ra;
    bdl[0].len = RING / 2;
    bdl[0].ioc = 0;
    bdl[1].addr = ra + RING / 2;
    bdl[1].len = RING / 2;
    bdl[1].ioc = 0;
    u64 ba = (u64)(uintptr_t)bdl;
    w32(sd + 0x18, (u32)ba);
    w32(sd + 0x1C, (u32)(ba >> 32));
    w32(sd + 0x08, RING);
    w16(sd + 0x0C, 1);
    w16(sd + 0x12, 0x0011);
    w8(sd + 2, (u8)((r8(sd + 2) & 0x0F) | (1 << 4)));
    w8(sd + 3, 0x1C);
    w8(sd, (u8)(r8(sd) | 2));
    h_last = 0;
    h_rd = 0;
    h_wr = 0;
    return 0;
}

int hda_init(void) {
    for (int b = 0; b < 256 && !hb; b++)
        for (int d = 0; d < 32 && !hb; d++)
            for (int f = 0; f < 8; f++) {
                u32 id = pci_rd(b, d, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) {
                    if (f == 0)
                        break;
                    continue;
                }
                u32 cl = pci_rd(b, d, f, 8);
                if ((cl >> 24) == 4 && ((cl >> 16) & 0xFF) == 3) {
                    u32 bar = pci_rd(b, d, f, 0x10);
                    if (bar & 1)
                        continue;
                    u64 a = bar & ~0xFu;
                    if ((bar & 6) == 4)
                        a |= (u64)pci_rd(b, d, f, 0x14) << 32;
                    if (!a)
                        continue;
                    pci_wr(b, d, f, 4, pci_rd(b, d, f, 4) | 6);
                    if ((id & 0xFFFF) == 0x8086) {
                        u32 v = pci_rd(b, d, f, 0x44);
                        pci_wr(b, d, f, 0x44, v & ~7u);
                    }
                    if (a + 0x4000 > (16ull << 30)) {
                        if (!viru_mmio_map || !viru_mmio_map(a, 0x4000))
                            continue;
                    }
                    hb = (volatile u8 *)(uintptr_t)a;
                    h_ven = (u16)id;
                    h_dev = (u16)(id >> 16);
                    break;
                }
                if (f == 0 && !(pci_rd(b, d, 0, 0x0C) & 0x800000))
                    break;
            }
    if (!hb) {
        k_strcpy(h_info, "No se encontro tarjeta de sonido HDA", sizeof h_info);
        return -1;
    }
    if (ctrl_reset()) {
        k_strcpy(h_info, "La tarjeta de sonido no respondio al reinicio", sizeof h_info);
        hb = 0;
        return -2;
    }
    u16 st = r16(0x0E);
    if (!st) {
        hsleep(100);
        st = r16(0x0E);
    }
    rings_setup();
    int ok = -1;
    for (int c = 0; c < 15 && ok; c++)
        if (st & (1 << c)) {
            h_cad = c;
            use_imm = 0;
            if (param(0, 0) == 0xFFFFFFFFu) {
                use_imm = 1;
            }
            u32 v = param(0, 0);
            if (v == 0xFFFFFFFFu || !v)
                continue;
            if ((v >> 16) == 0x8086 && (v & 0xFFFF) >= 0x2800) {
                continue;
            }
            ok = codec_setup();
        }
    if (ok) {
        for (int c = 0; c < 15 && ok; c++)
            if (st & (1 << c)) {
                h_cad = c;
                ok = codec_setup();
            }
    }
    if (ok) {
        k_strcpy(h_info, "Tarjeta de sonido sin salida utilizable (codec)", sizeof h_info);
        return -3;
    }
    if (stream_setup()) {
        k_strcpy(h_info, "La tarjeta de sonido no tiene flujos de salida", sizeof h_info);
        return -4;
    }
    static const char *hx = "0123456789abcdef";
    char *p = h_info;
    const char *s = "Audio HD ";
    while (*s)
        *p++ = *s++;
    for (int i = 12; i >= 0; i -= 4)
        *p++ = hx[(h_ven >> i) & 15];
    *p++ = ':';
    for (int i = 12; i >= 0; i -= 4)
        *p++ = hx[(h_dev >> i) & 15];
    s = ", codec ";
    while (*s)
        *p++ = *s++;
    for (int i = 28; i >= 0; i -= 4)
        *p++ = hx[(h_cvid >> i) & 15];
    s = ", salidas ";
    while (*s)
        *p++ = *s++;
    *p++ = (char)('0' + (h_npin > 9 ? 9 : h_npin));
    *p = 0;
    h_ok = 1;
    return 0;
}
int hda_ready(void) {
    return h_ok;
}
const char *hda_desc(void) {
    return h_info[0] ? h_info : "Sonido sin iniciar";
}
int hda_volume(void) {
    return h_vol;
}
void hda_set_volume(int v) {
    h_vol = v < 0 ? 0 : v > 100 ? 100
                                : v;
}

static void chime_pump(void);
void hda_poll(void) {
    if (!h_ok)
        return;
    u32 lp = r32(sd + 4);
    if (lp >= RING)
        return;
    u32 d = (lp + RING - h_last) % RING;
    if (d) {
        u64 old = h_rd;
        h_rd += d;
        h_last = lp;
        u64 z0 = old;
        if (h_wr > RING && h_wr - RING > z0)
            z0 = h_wr - RING;
        for (u64 q = z0; q < h_rd;) {
            u32 o = (u32)(q % RING), c = (u32)(h_rd - q);
            if (c > RING - o)
                c = RING - o;
            memset(ring + o, 0, c);
            q += c;
        }
    }
    chime_pump();
}
static int ring_put(const uint8_t *pcm, int n) {
    if (h_wr < h_rd + 256)
        h_wr = h_rd + LEAD;
    u64 fill = h_wr - h_rd;
    if (fill >= MAXFILL)
        return 0;
    int k = (int)(MAXFILL - fill);
    if (k > n)
        k = n;
    k &= ~3;
    int v = h_vol * h_vol * 256 / 10000;
    for (int i = 0; i < k; i += 2) {
        int s = (int16_t)(pcm[i] | (pcm[i + 1] << 8));
        s = s * v / 256;
        u32 o = (u32)((h_wr + (u64)i) % RING);
        ring[o] = (u8)s;
        ring[o + 1] = (u8)(s >> 8);
    }
    h_wr += (u64)k;
    return k;
}
int hda_write(const uint8_t *pcm, int n) {
    n &= ~3;
    if (n <= 0)
        return 0;
    if (!h_ok) {
        u32 now = kticks();
        if (!v_t0)
            v_t0 = now;
        u64 rd = (u64)(now - v_t0) * 1920u;
        if (v_wr < rd)
            v_wr = rd;
        u64 room = rd + MAXFILL > v_wr ? rd + MAXFILL - v_wr : 0;
        if ((u64)n > room)
            n = (int)room & ~3;
        v_wr += (u64)n;
        return n;
    }
    hda_poll();
    return ring_put(pcm, n);
}

static const int16_t SIN64[64] = {0, 803, 1598, 2378, 3135, 3861, 4551, 5196, 5792, 6332, 6811, 7224, 7567, 7838, 8034, 8152, 8191, 8152, 8034, 7838, 7567, 7224, 6811, 6332, 5792, 5196, 4551, 3861, 3135, 2378, 1598, 803, 0, -803, -1598, -2378, -3135, -3861, -4551, -5196, -5792, -6332, -6811, -7224, -7567, -7838, -8034, -8152, -8191, -8152, -8034, -7838, -7567, -7224, -6811, -6332, -5792, -5196, -4551, -3861, -3135, -2378, -1598, -803};
static const short CH_HZ[3][6] = {{659, 784, 880, 988, 1175, 0}, {784, 1047, 0}, {1175, 988, 880, 784, 659, 0}};
static const short CH_MS[3][6] = {{140, 140, 140, 160, 520, 0}, {130, 420, 0}, {150, 150, 150, 170, 560, 0}};
static int ch_k = -1, ch_i, ch_pos;
static u32 ch_ph;
void hda_chime(int kind) {
    if (!h_ok || kind < 0 || kind > 2)
        return;
    ch_k = kind;
    ch_i = 0;
    ch_pos = 0;
    ch_ph = 0;
    hda_poll();
}
int hda_chime_busy(void) {
    return ch_k >= 0;
}
static void chime_pump(void) {
    static int busy;
    if (ch_k < 0 || busy)
        return;
    busy = 1;
    u8 b[2048];
    for (int guard = 0; guard < 16 && ch_k >= 0; guard++) {
        int hz = CH_HZ[ch_k][ch_i];
        if (!hz) {
            ch_k = -1;
            break;
        }
        int len = 48 * CH_MS[ch_k][ch_i], n = 0;
        u32 inc = (u32)hz * 64u * 65536u / 48000u;
        while (n < (int)sizeof b && ch_pos < len) {
            int env = ch_pos < 480 ? ch_pos * 256 / 480 : (len - ch_pos) * 256 / (len - 480 + 1);
            int v = (SIN64[(ch_ph >> 16) & 63] + SIN64[(ch_ph >> 15) & 63] / 4) * env / 256 / 2;
            ch_ph += inc;
            b[n] = (u8)v;
            b[n + 1] = (u8)(v >> 8);
            b[n + 2] = (u8)v;
            b[n + 3] = (u8)(v >> 8);
            n += 4;
            ch_pos++;
        }
        int k = ring_put(b, n);
        if (k < n) {
            ch_pos -= (n - k) / 4;
            ch_ph -= inc * (u32)((n - k) / 4);
            break;
        }
        if (ch_pos >= len) {
            ch_i++;
            ch_pos = 0;
        }
    }
    busy = 0;
}

static void tone(int hz, int ms) {
    static const int16_t S[16] = {0, 3135, 5792, 7568, 8191, 7568, 5792, 3135, 0, -3135, -5792, -7568, -8191, -7568, -5792, -3135};
    u8 b[1024];
    int total = 48 * ms, done = 0;
    u32 ph = 0, inc = (u32)hz * 16u * 65536u / 48000u;
    u32 t = kticks();
    while (done < total && (int)(kticks() - t) < ms / 10 + 200) {
        int n = 0;
        while (n < (int)sizeof b && done + n / 4 < total) {
            int16_t v = S[(ph >> 16) & 15];
            ph += inc;
            b[n] = (u8)v;
            b[n + 1] = (u8)(v >> 8);
            b[n + 2] = (u8)v;
            b[n + 3] = (u8)(v >> 8);
            n += 4;
        }
        int off = 0;
        while (off < n) {
            int k = hda_write(b + off, n - off);
            off += k;
            if (!k)
                hda_poll();
        }
        done += n / 4;
    }
}
int hda_cmd(char *l) {
    while (*l == ' ')
        l++;
    if (!k_strcmp(l, "sonido") || !k_strcmp(l, "audio")) {
        kprintf("%s\n", hda_desc());
        if (h_ok)
            kprintf("Volumen %d%%. Prueba: sonido prueba   Volumen: sonido volumen 0..100\n", h_vol);
        else
            kprintf("Sin sonido: los programas siguen funcionando, en silencio.\n");
        return 1;
    }
    if (!k_strcmp(l, "sonido prueba")) {
        if (!h_ok) {
            kprintf("%s\n", hda_desc());
            return 1;
        }
        kprintf("Tocando do-mi-sol...\n");
        tone(523, 300);
        tone(659, 300);
        tone(784, 500);
        return 1;
    }
    if (k_startswith(l, "sonido volumen")) {
        const char *a = l + 14;
        while (*a == ' ')
            a++;
        int v = 0;
        while (*a >= '0' && *a <= '9')
            v = v * 10 + (*a++ - '0');
        hda_set_volume(v);
        kprintf("Volumen %d%%\n", h_vol);
        return 1;
    }
    return 0;
}
#endif
