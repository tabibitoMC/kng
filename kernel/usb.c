#include "viru.h"
#include "usb.h"
#include "disk.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

void (*usb_key_hook)(uint8_t sc);
void (*usb_mouse_hook)(int dx, int dy, int b, int wheel);

#if defined(HOSTNET) || !defined(__x86_64__)
int usb_init(void) {
    return -1;
}
void usb_poll(void) {}
const char *usb_desc(void) {
    return "USB no disponible en este modo";
}
int usb_count(void) {
    return 0;
}
const char *usb_name(int i) {
    (void)i;
    return "";
}
int usb_kind(int i) {
    (void)i;
    return 0;
}
int usb_cmd(char *line) {
    (void)line;
    return 0;
}
int usb_disk_count(void) {
    return 0;
}
int usb_disk_id(int k) {
    (void)k;
    return -1;
}
uint64_t usb_disk_sectors(int id) {
    (void)id;
    return 0;
}
int usb_disk_read(int id, uint32_t lba, uint32_t n, void *buf) {
    (void)id;
    (void)lba;
    (void)n;
    (void)buf;
    return -1;
}
int usb_disk_write(int id, uint32_t lba, uint32_t n, const void *buf) {
    (void)id;
    (void)lba;
    (void)n;
    (void)buf;
    return -1;
}
uint32_t usb_disk_gen(void) {
    return 0;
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
static void msleep(int ms) {
    u32 t = kticks();
    int n = (ms + 9) / 10 + 1;
    long guard = (long)ms * 400000;
    while ((int)(kticks() - t) < n && guard-- > 0)
        __asm__ volatile("pause");
}
#define BARRIER() __asm__ volatile("" ::: "memory")

/* ---------------- estructuras del controlador ---------------- */

typedef struct {
    u64 p;
    u32 s;
    u32 c;
} Trb;

#define RN 256
typedef struct {
    Trb *t;
    int i, cyc;
} Ring;

#define MAXHC 4
#define MAXD 24
#define SP_PAGES 256

typedef struct {
    volatile u8 *cap, *op, *rt;
    volatile u32 *db;
    int nports, nslots, csz;
    u8 usb3[256];
    Ring cr;
    Trb *ev;
    int ei, ecyc;
    volatile int cmd_done, cmd_code, cmd_slot;
    u32 port_chg[8];
    u64 *dcbaa;
    int idx;
} Hc;

typedef struct {
    int dci, mps, kind, iface, interval;
    Ring r;
    u8 *buf;
    volatile int done, code;
    volatile u32 res;
} Ep;

typedef struct {
    int used, ready, slot, kind, speed, port, route, depth, parent, pport;
    int tt_slot, tt_port, mps0, nports, cfg;
    Hc *hc;
    Ring ep0;
    volatile int done0, code0;
    Ep ep[3];
    int nep;
    u8 *ictx, *octx;
    char name[48];
    u8 prev[8];
    int rep_sc, lun;
    u32 rep_t, rep_last, tag;
    u32 nblk, bsz;
    u32 hub_poll;
    u16 hub_seen;
} Dev;

static Hc hcs[MAXHC];
static int nhc;
static Dev devs[MAXD];
static char info[96] = "Sin controlador USB";
static u32 disk_gen;

static Trb cmdring[MAXHC][RN] __attribute__((aligned(4096)));
static Trb evring[MAXHC][RN] __attribute__((aligned(4096)));
static u64 erst[MAXHC][2] __attribute__((aligned(64)));
static u64 dcbaas[MAXHC][256] __attribute__((aligned(4096)));
static u64 spa[MAXHC][256] __attribute__((aligned(4096)));
static u8 (*sp_pool)[4096];
static int sp_used;
static Trb (*dring)[4][RN];
static u8 (*dctx_in)[4096];
static u8 (*dctx_out)[4096];
static u8 (*dbuf)[3][512];
static u8 *cbuf, *bulkbuf, *cbw, *csw;
#define CBUF_N 1024

static void *amalloc(size_t n, size_t al) {
    u8 *p = kmalloc(n + al);
    if (!p)
        return 0;
    uintptr_t a = ((uintptr_t)p + al - 1) & ~(uintptr_t)(al - 1);
    memset((void *)a, 0, n);
    return (void *)a;
}
static int pools(void) {
    if (dring)
        return 0;
    dring = amalloc(sizeof(Trb) * MAXD * 4 * RN, 4096);
    dctx_in = amalloc(4096 * MAXD, 4096);
    dctx_out = amalloc(4096 * MAXD, 4096);
    dbuf = amalloc(512 * 3 * MAXD, 4096);
    cbuf = amalloc(4096, 4096);
    bulkbuf = amalloc(65536, 65536);
    cbw = amalloc(64, 64);
    csw = amalloc(64, 64);
    return dring && dctx_in && dctx_out && dbuf && cbuf && bulkbuf && cbw && csw ? 0 : -1;
}

static inline u32 r32(volatile u8 *b, int o) {
    return *(volatile u32 *)(b + o);
}
static inline void w32(volatile u8 *b, int o, u32 v) {
    *(volatile u32 *)(b + o) = v;
}
static inline void w64(volatile u8 *b, int o, u64 v) {
    *(volatile u32 *)(b + o) = (u32)v;
    *(volatile u32 *)(b + o + 4) = (u32)(v >> 32);
}
static inline u64 pa(const void *p) {
    return (u64)(uintptr_t)p;
}

static void ring_init(Ring *r, Trb *t) {
    memset(t, 0, sizeof(Trb) * RN);
    r->t = t;
    r->i = 0;
    r->cyc = 1;
    t[RN - 1].p = pa(t);
    t[RN - 1].c = (6u << 10) | 2u;
}
static Trb *ring_put(Ring *r, u64 p, u32 s, u32 c) {
    Trb *x = &r->t[r->i];
    x->p = p;
    x->s = s;
    BARRIER();
    x->c = (c & ~1u) | (u32)r->cyc;
    r->i++;
    if (r->i == RN - 1) {
        Trb *l = &r->t[RN - 1];
        BARRIER();
        l->c = (6u << 10) | 2u | (u32)r->cyc;
        r->i = 0;
        r->cyc ^= 1;
    }
    return x;
}

/* ---------------- eventos ---------------- */

static Dev *dev_by_slot(Hc *h, int slot) {
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].hc == h && devs[i].slot == slot)
            return &devs[i];
    return 0;
}
static void hid_report(Dev *d, Ep *e, int len);
static void ep_queue(Dev *d, Ep *e);

static void ev_handle(Hc *h, Trb *t) {
    int type = (t->c >> 10) & 63;
    if (type == 33) {
        h->cmd_code = (int)(t->s >> 24);
        h->cmd_slot = (int)(t->c >> 24);
        h->cmd_done = 1;
    } else if (type == 34) {
        int port = (int)((t->p >> 24) & 0xFF);
        if (port > 0 && port < 256)
            h->port_chg[port >> 5] |= 1u << (port & 31);
    } else if (type == 32) {
        int slot = (int)(t->c >> 24), dci = (int)((t->c >> 16) & 31);
        int code = (int)(t->s >> 24);
        u32 res = t->s & 0xFFFFFF;
        Dev *d = dev_by_slot(h, slot);
        if (!d)
            return;
        if (dci == 1) {
            d->code0 = code;
            d->done0 = 1;
            return;
        }
        for (int k = 0; k < d->nep; k++) {
            Ep *e = &d->ep[k];
            if (e->dci != dci)
                continue;
            if (e->kind == USB_TECLADO || e->kind == USB_RATON) {
                if (code == 1 || code == 13)
                    hid_report(d, e, e->mps - (int)res);
                if (code == 1 || code == 13 || code == 4)
                    ep_queue(d, e);
                else
                    e->code = code;
            } else {
                e->code = code;
                e->res = res;
                e->done = 1;
            }
        }
    }
}
static void ev_pump(Hc *h) {
    int n = 0;
    while (n < 64) {
        Trb *t = &h->ev[h->ei];
        if ((int)(t->c & 1) != h->ecyc)
            break;
        BARRIER();
        Trb c = *t;
        h->ei++;
        if (h->ei == RN) {
            h->ei = 0;
            h->ecyc ^= 1;
        }
        ev_handle(h, &c);
        n++;
    }
    if (n)
        w64(h->rt, 0x20 + 0x18, pa(&h->ev[h->ei]) | 8);
}
static int wait_on(Hc *h, volatile int *f, int ms) {
    u32 t0 = kticks();
    long guard = (long)ms * 200000;
    while (!*f) {
        ev_pump(h);
        if (*f)
            break;
        if ((int)(kticks() - t0) > ms / 10 + 2 || guard-- <= 0)
            return -1;
        __asm__ volatile("pause");
    }
    return 0;
}
static int hc_cmd(Hc *h, u64 p, u32 s, u32 c) {
    h->cmd_done = 0;
    ring_put(&h->cr, p, s, c);
    h->db[0] = 0;
    if (wait_on(h, &h->cmd_done, 3000))
        return -1;
    return h->cmd_code;
}

/* ---------------- transferencias ---------------- */

static u32 *ictx(Dev *d, int i) {
    return (u32 *)(d->ictx + i * d->hc->csz);
}
static u32 *octx(Dev *d, int i) {
    return (u32 *)(d->octx + i * d->hc->csz);
}
static void ep_recover(Dev *d, int dci, Ring *r) {
    hc_cmd(d->hc, 0, 0, (14u << 10) | ((u32)d->slot << 24) | ((u32)dci << 16));
    hc_cmd(d->hc, pa(&r->t[r->i]) | (u64)r->cyc, 0, (16u << 10) | ((u32)d->slot << 24) | ((u32)dci << 16));
}
static int ctrl(Dev *d, u8 rt, u8 req, u16 val, u16 idx, u16 len, void *buf) {
    if (len > CBUF_N)
        len = CBUF_N;
    int in = rt & 0x80;
    u64 setup = (u64)rt | ((u64)req << 8) | ((u64)val << 16) | ((u64)idx << 32) | ((u64)len << 48);
    u32 trt = len ? (in ? 3u : 2u) : 0u;
    if (!in && len)
        memcpy(cbuf, buf, len);
    else if (len)
        memset(cbuf, 0, len);
    d->done0 = 0;
    ring_put(&d->ep0, setup, 8, (2u << 10) | (1u << 6) | (trt << 16));
    if (len)
        ring_put(&d->ep0, pa(cbuf), len, (3u << 10) | (in ? (1u << 16) : 0));
    ring_put(&d->ep0, 0, 0, (4u << 10) | (1u << 5) | ((len && in) ? 0 : (1u << 16)));
    d->hc->db[d->slot] = 1;
    if (wait_on(d->hc, &d->done0, 2000)) {
        ep_recover(d, 1, &d->ep0);
        return -1;
    }
    if (d->code0 != 1 && d->code0 != 13) {
        ep_recover(d, 1, &d->ep0);
        return -1;
    }
    if (in && len && buf)
        memcpy(buf, cbuf, len);
    return 0;
}
static void ep_queue(Dev *d, Ep *e) {
    ring_put(&e->r, pa(e->buf), (u32)e->mps, (1u << 10) | (1u << 5) | (1u << 2));
    d->hc->db[d->slot] = (u32)e->dci;
}
static int bulk(Dev *d, Ep *e, void *buf, u32 len, int ms) {
    e->done = 0;
    ring_put(&e->r, pa(buf), len, (1u << 10) | (1u << 5) | (1u << 2));
    d->hc->db[d->slot] = (u32)e->dci;
    if (wait_on(d->hc, &e->done, ms))
        return -1;
    if (e->code != 1 && e->code != 13)
        return -2;
    return (int)(len - e->res);
}

/* ---------------- teclado y raton (protocolo de arranque) ---------------- */

static const u16 HID2SC[0x66] = {
    0, 0, 0, 0, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26,
    0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, 0x02, 0x03,
    0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A,
    0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40,
    0x41, 0x42, 0x43, 0x44, 0x57, 0x58, 0x137, 0x46, 0, 0x152, 0x147, 0x149, 0x153, 0x14F, 0x151, 0x14D,
    0x14B, 0x150, 0x148, 0x45, 0x135, 0x37, 0x4A, 0x4E, 0x11C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47,
    0x48, 0x49, 0x52, 0x53, 0x56, 0x15D};
static const u16 MOD2SC[8] = {0x1D, 0x2A, 0x38, 0x15B, 0x11D, 0x36, 0x138, 0x15C};

static void send_sc(u16 sc, int up) {
    if (!usb_key_hook || !sc)
        return;
    if (sc & 0x100)
        usb_key_hook(0xE0);
    usb_key_hook((u8)((sc & 0x7F) | (up ? 0x80 : 0)));
}
static int has_key(const u8 *r, u8 k) {
    for (int i = 2; i < 8; i++)
        if (r[i] == k)
            return 1;
    return 0;
}
static void hid_report(Dev *d, Ep *e, int len) {
    u8 *b = e->buf;
    if (e->kind == USB_RATON) {
        if (len < 3 || !usb_mouse_hook)
            return;
        usb_mouse_hook((signed char)b[1], (signed char)b[2], b[0] & 7, len > 3 ? (signed char)b[3] : 0);
        return;
    }
    if (len < 8 || b[2] == 1)
        return;
    u8 *p = d->prev;
    for (int i = 0; i < 8; i++) {
        int was = (p[0] >> i) & 1, now = (b[0] >> i) & 1;
        if (was != now)
            send_sc(MOD2SC[i], !now);
    }
    for (int i = 2; i < 8; i++)
        if (p[i] > 3 && p[i] < 0x66 && !has_key(b, p[i])) {
            send_sc(HID2SC[p[i]], 1);
            if (d->rep_sc == HID2SC[p[i]])
                d->rep_sc = 0;
        }
    for (int i = 2; i < 8; i++)
        if (b[i] > 3 && b[i] < 0x66 && !has_key(p, b[i])) {
            u16 sc = HID2SC[b[i]];
            send_sc(sc, 0);
            if (sc && b[i] != 0x39 && b[i] != 0x53) {
                d->rep_sc = sc;
                d->rep_t = kticks();
                d->rep_last = d->rep_t;
            }
        }
    memcpy(p, b, 8);
}

/* ---------------- memorias USB (Bulk-Only + SCSI) ---------------- */

static int scsi(Dev *d, const u8 *cmd, int clen, void *data, u32 len, int in) {
    Ep *ei = &d->ep[0], *eo = &d->ep[1];
    memset(cbw, 0, 31);
    cbw[0] = 'U';
    cbw[1] = 'S';
    cbw[2] = 'B';
    cbw[3] = 'C';
    u32 tag = ++d->tag;
    memcpy(cbw + 4, &tag, 4);
    memcpy(cbw + 8, &len, 4);
    cbw[12] = in ? 0x80 : 0;
    cbw[13] = (u8)d->lun;
    cbw[14] = (u8)clen;
    memcpy(cbw + 15, cmd, (size_t)clen);
    if (bulk(d, eo, cbw, 31, 3000) < 0) {
        ep_recover(d, eo->dci, &eo->r);
        return -1;
    }
    if (len) {
        if (!in)
            memcpy(bulkbuf, data, len);
        int r = bulk(d, in ? ei : eo, bulkbuf, len, 8000);
        if (r < 0) {
            Ep *e = in ? ei : eo;
            ctrl(d, 0x02, 1, 0, (u16)((in ? 0x80 : 0) | (e->dci / 2)), 0, 0);
            ep_recover(d, e->dci, &e->r);
        } else if (in)
            memcpy(data, bulkbuf, len);
    }
    memset(csw, 0, 13);
    int r = bulk(d, ei, csw, 13, 3000);
    if (r < 0) {
        ctrl(d, 0x02, 1, 0, (u16)(0x80 | (ei->dci / 2)), 0, 0);
        ep_recover(d, ei->dci, &ei->r);
        r = bulk(d, ei, csw, 13, 3000);
        if (r < 0)
            return -1;
    }
    if (csw[0] != 'U' || csw[1] != 'S' || csw[2] != 'B' || csw[3] != 'S')
        return -1;
    return csw[12] ? -2 : 0;
}
static int msc_setup(Dev *d) {
    u8 c[16], b[64];
    int ok = 0;
    for (int i = 0; i < 12 && !ok; i++) {
        memset(c, 0, sizeof c);
        if (scsi(d, c, 6, 0, 0, 1) == 0) {
            ok = 1;
            break;
        }
        memset(c, 0, sizeof c);
        c[0] = 0x03;
        c[4] = 18;
        scsi(d, c, 6, b, 18, 1);
        msleep(100);
    }
    memset(c, 0, sizeof c);
    c[0] = 0x12;
    c[4] = 36;
    if (scsi(d, c, 6, b, 36, 1) == 0 && !d->name[0]) {
        char n[48];
        int k = 0;
        for (int i = 8; i < 32 && k < 40; i++) {
            char ch = (char)b[i];
            if (ch < 32 || ch > 126)
                ch = ' ';
            if (ch == ' ' && (k == 0 || n[k - 1] == ' '))
                continue;
            n[k++] = ch;
        }
        while (k && n[k - 1] == ' ')
            k--;
        n[k] = 0;
        k_strcpy(d->name, n, sizeof d->name);
    }
    memset(c, 0, sizeof c);
    c[0] = 0x25;
    if (scsi(d, c, 10, b, 8, 1))
        return -1;
    d->nblk = ((u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]) + 1;
    d->bsz = (u32)b[4] << 24 | (u32)b[5] << 16 | (u32)b[6] << 8 | b[7];
    if (d->bsz != 512 || d->nblk < 16)
        return -1;
    (void)ok;
    return 0;
}

/* ---------------- enumeracion ---------------- */

static void dev_free(Dev *d) {
    if (!d->used)
        return;
    int was_disk = d->kind == USB_MEMORIA && d->ready;
    if (d->slot)
        hc_cmd(d->hc, 0, 0, (10u << 10) | ((u32)d->slot << 24));
    if (d->slot)
        d->hc->dcbaa[d->slot] = 0;
    d->used = 0;
    d->ready = 0;
    if (was_disk)
        disk_gen++;
}
static void detach_tree(Dev *d) {
    int me = (int)(d - devs);
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].parent == me)
            detach_tree(&devs[i]);
    if (d->used && d->name[0])
        kprintf("[usb] desconectado: %s\n", d->name);
    dev_free(d);
}
static void str_desc(Dev *d, int idx, char *out, int max) {
    u8 b[256];
    out[0] = 0;
    if (!idx || ctrl(d, 0x80, 6, (u16)(0x300 | idx), 0x409, 255, b))
        return;
    int n = b[0], k = 0;
    for (int i = 2; i + 1 < n && k < max - 1; i += 2) {
        u16 ch = (u16)(b[i] | b[i + 1] << 8);
        out[k++] = (ch >= 32 && ch < 127) ? (char)ch : (ch ? '?' : ' ');
    }
    while (k && out[k - 1] == ' ')
        k--;
    out[k] = 0;
}
static int iv_code(int speed, int kind, int binterval) {
    if (kind == 6 || kind == 2)
        return 0;
    if (speed >= 3) {
        int v = binterval - 1;
        return v < 0 ? 0 : v > 15 ? 15
                                  : v;
    }
    int f = binterval * 8, e = 3;
    while ((1 << (e + 1)) <= f && e < 10)
        e++;
    return e;
}
static int configure(Dev *d, int hub, int nports) {
    memset(d->ictx, 0, 4096);
    u32 add = 1;
    int maxdci = 1;
    for (int k = 0; k < d->nep; k++) {
        Ep *e = &d->ep[k];
        add |= 1u << e->dci;
        if (e->dci > maxdci)
            maxdci = e->dci;
    }
    ictx(d, 0)[1] = add;
    memcpy(ictx(d, 1), octx(d, 0), (size_t)d->hc->csz);
    u32 *s = ictx(d, 1);
    s[0] = (s[0] & ~(31u << 27)) | ((u32)maxdci << 27);
    if (hub) {
        s[0] |= 1u << 26;
        s[1] = (s[1] & 0x00FFFFFF) | ((u32)nports << 24);
    }
    for (int k = 0; k < d->nep; k++) {
        Ep *e = &d->ep[k];
        u32 *c = ictx(d, 1 + e->dci);
        int t = e->kind == USB_MEMORIA ? ((e->dci & 1) ? 6 : 2) : 7;
        c[0] = (u32)iv_code(d->speed, t, e->interval) << 16;
        c[1] = (3u << 1) | ((u32)t << 3) | ((u32)e->mps << 16);
        c[2] = (u32)pa(e->r.t) | 1u;
        c[3] = (u32)(pa(e->r.t) >> 32);
        c[4] = t == 7 ? ((u32)e->mps | ((u32)e->mps << 16)) : 1024u;
    }
    return hc_cmd(d->hc, pa(d->ictx), 0, (12u << 10) | ((u32)d->slot << 24)) == 1 ? 0 : -1;
}
static int hub_setup(Dev *d) {
    u8 b[16];
    int ss = d->speed >= 4;
    if (ctrl(d, 0xA0, 6, ss ? 0x2A00 : 0x2900, 0, ss ? 12 : 9, b))
        return -1;
    d->nports = b[2] > 15 ? 15 : b[2];
    if (ss)
        ctrl(d, 0x20, 12, (u16)d->depth, 0, 0, 0);
    for (int p = 1; p <= d->nports; p++)
        ctrl(d, 0x23, 3, 8, (u16)p, 0, 0);
    msleep(b[5] * 2 + 50);
    d->hub_poll = 0;
    d->hub_seen = 0;
    return 0;
}
static int enumerate(Hc *h, int port, int speed, int route, int depth, int parent, int pport, int tt_slot, int tt_port);

static int add_function(Dev *d, const u8 *cfg, int tot) {
    int best = 0, iface = -1;
    for (int i = 0; i + 2 <= tot && cfg[i]; i += cfg[i]) {
        if (cfg[i + 1] != 4 || cfg[i] < 9)
            continue;
        int cl = cfg[i + 5], sub = cfg[i + 6], pr = cfg[i + 7], k = 0;
        if (cl == 3 && sub == 1 && pr == 1)
            k = USB_TECLADO;
        else if (cl == 3 && sub == 1 && pr == 2)
            k = USB_RATON;
        else if (cl == 8 && pr == 0x50)
            k = USB_MEMORIA;
        else if (cl == 9)
            k = USB_HUB;
        if (!k)
            continue;
        if (k == USB_MEMORIA || k == USB_HUB) {
            if (d->nep)
                continue;
        } else if (d->kind == USB_MEMORIA || d->kind == USB_HUB)
            continue;
        if (d->nep >= 2 && k != USB_MEMORIA)
            continue;
        iface = cfg[i + 2];
        int want_in = 1, want_out = k == USB_MEMORIA;
        for (int j = i + cfg[i]; j + 2 <= tot && cfg[j] && cfg[j + 1] != 4; j += cfg[j]) {
            if (cfg[j + 1] != 5 || cfg[j] < 7)
                continue;
            int addr = cfg[j + 2], at = cfg[j + 3] & 3, mps = (cfg[j + 4] | cfg[j + 5] << 8) & 0x7FF;
            int isin = addr & 0x80;
            if (k == USB_MEMORIA ? at != 2 : at != 3)
                continue;
            if ((isin && !want_in) || (!isin && !want_out))
                continue;
            if (d->nep >= 3)
                break;
            Ep *e = &d->ep[d->nep];
            int ix = (int)(d - devs);
            e->dci = (addr & 15) * 2 + (isin ? 1 : 0);
            e->mps = mps ? mps : 8;
            if (k != USB_MEMORIA && e->mps > 64)
                e->mps = 64;
            e->kind = k;
            e->iface = iface;
            e->interval = cfg[j + 6];
            e->buf = dbuf[ix][d->nep];
            ring_init(&e->r, dring[ix][1 + d->nep]);
            d->nep++;
            if (isin)
                want_in = 0;
            else
                want_out = 0;
        }
        if (k == USB_MEMORIA && (want_in || want_out)) {
            d->nep = 0;
            continue;
        }
        if (want_in && k != USB_MEMORIA)
            continue;
        if (!d->kind || (d->kind == USB_RATON && k == USB_TECLADO))
            d->kind = k;
        best = 1;
        if (k == USB_MEMORIA || k == USB_HUB)
            break;
    }
    if (d->kind == USB_MEMORIA && d->nep == 2 && !(d->ep[0].dci & 1)) {
        Ep t = d->ep[0];
        d->ep[0] = d->ep[1];
        d->ep[1] = t;
    }
    return best;
}

static int enumerate(Hc *h, int port, int speed, int route, int depth, int parent, int pport, int tt_slot, int tt_port) {
    int ix = -1;
    for (int i = 0; i < MAXD; i++)
        if (!devs[i].used) {
            ix = i;
            break;
        }
    if (ix < 0)
        return -1;
    Dev *d = &devs[ix];
    memset(d, 0, sizeof *d);
    d->used = 1;
    d->hc = h;
    d->port = port;
    d->speed = speed;
    d->route = route;
    d->depth = depth;
    d->parent = parent;
    d->pport = pport;
    d->tt_slot = tt_slot;
    d->tt_port = tt_port;
    d->ictx = dctx_in[ix];
    d->octx = dctx_out[ix];
    memset(d->octx, 0, 4096);
    memset(d->ictx, 0, 4096);
    int code = hc_cmd(h, 0, 0, 9u << 10);
    if (code != 1 || !h->cmd_slot) {
        d->used = 0;
        return -1;
    }
    d->slot = h->cmd_slot;
    h->dcbaa[d->slot] = pa(d->octx);
    ring_init(&d->ep0, dring[ix][0]);
    d->mps0 = speed >= 4 ? 512 : speed == 3 ? 64
                                            : 8;
    ictx(d, 0)[1] = 3;
    u32 *s = ictx(d, 1);
    s[0] = (u32)route | ((u32)speed << 20) | (1u << 27);
    s[1] = (u32)port << 16;
    if (tt_slot)
        s[2] = (u32)tt_slot | ((u32)tt_port << 8);
    u32 *e0 = ictx(d, 2);
    e0[1] = (3u << 1) | (4u << 3) | ((u32)d->mps0 << 16);
    e0[2] = (u32)pa(d->ep0.t) | 1u;
    e0[3] = (u32)(pa(d->ep0.t) >> 32);
    e0[4] = 8;
    if (hc_cmd(h, pa(d->ictx), 0, (11u << 10) | ((u32)d->slot << 24)) != 1) {
        dev_free(d);
        return -1;
    }
    msleep(5);
    u8 dd[18];
    if (ctrl(d, 0x80, 6, 0x100, 0, 8, dd)) {
        dev_free(d);
        return -1;
    }
    if (speed < 4 && dd[7] && dd[7] != d->mps0) {
        d->mps0 = dd[7];
        memset(d->ictx, 0, 4096);
        ictx(d, 0)[1] = 2;
        u32 *e = ictx(d, 2);
        e[1] = (3u << 1) | (4u << 3) | ((u32)d->mps0 << 16);
        e[2] = (u32)pa(d->ep0.t) | 1u;
        e[3] = (u32)(pa(d->ep0.t) >> 32);
        e[4] = 8;
        hc_cmd(h, pa(d->ictx), 0, (13u << 10) | ((u32)d->slot << 24));
    }
    if (ctrl(d, 0x80, 6, 0x100, 0, 18, dd)) {
        dev_free(d);
        return -1;
    }
    u8 *cfg = kmalloc(1024);
    if (!cfg) {
        dev_free(d);
        return -1;
    }
    int tot = 0;
    if (ctrl(d, 0x80, 6, 0x200, 0, 9, cfg) == 0) {
        tot = cfg[2] | cfg[3] << 8;
        if (tot > 1024)
            tot = 1024;
        if (tot < 9 || ctrl(d, 0x80, 6, 0x200, 0, (u16)tot, cfg))
            tot = 0;
    }
    str_desc(d, dd[15], d->name, sizeof d->name);
    if (!d->name[0])
        str_desc(d, dd[14], d->name, sizeof d->name);
    int found = tot ? add_function(d, cfg, tot) : 0;
    d->cfg = tot ? cfg[5] : 1;
    kfree(cfg);
    if (dd[4] == 9)
        d->kind = USB_HUB;
    ctrl(d, 0x00, 9, (u16)d->cfg, 0, 0, 0);
    if (!found) {
        if (!d->name[0])
            k_strcpy(d->name, "Dispositivo USB", sizeof d->name);
        d->ready = 1;
        kprintf("[usb] %s (sin driver; clase %d)\n", d->name, dd[4]);
        return 0;
    }
    if (d->kind == USB_HUB && !d->nep) {
        d->ready = 1;
        return 0;
    }
    if (d->kind == USB_HUB && hub_setup(d)) {
        d->nports = 0;
        d->ready = 1;
        return 0;
    }
    if (configure(d, d->kind == USB_HUB, d->nports)) {
        kprintf("[usb] no se pudo configurar %s\n", d->name);
        d->ready = 1;
        d->kind = USB_OTRO;
        return 0;
    }
    if (d->kind == USB_HUB) {
        if (!d->name[0])
            k_strcpy(d->name, "Hub USB", sizeof d->name);
        d->ready = 1;
        kprintf("[usb] hub con %d puertos\n", d->nports);
        return 0;
    }
    if (d->kind == USB_MEMORIA) {
        if (msc_setup(d)) {
            kprintf("[usb] la memoria USB no respondio\n");
            d->kind = USB_OTRO;
            d->ready = 1;
            return 0;
        }
        if (!d->name[0])
            k_strcpy(d->name, "Memoria USB", sizeof d->name);
        d->ready = 1;
        disk_gen++;
        kprintf("[usb] memoria: %s (%u MB)\n", d->name, (unsigned)(d->nblk / 2048));
        return 0;
    }
    for (int k = 0; k < d->nep; k++) {
        ctrl(d, 0x21, 0x0B, 0, (u16)d->ep[k].iface, 0, 0);
        ctrl(d, 0x21, 0x0A, 0, (u16)d->ep[k].iface, 0, 0);
        ep_queue(d, &d->ep[k]);
    }
    if (!d->name[0])
        k_strcpy(d->name, d->kind == USB_TECLADO ? "Teclado USB" : "Raton USB", sizeof d->name);
    d->ready = 1;
    kprintf("[usb] %s: %s\n", d->kind == USB_TECLADO ? "teclado" : "raton", d->name);
    return 0;
}

/* ---------------- puertos ---------------- */

static volatile u32 *portsc(Hc *h, int p) {
    return (volatile u32 *)(h->op + 0x400 + 0x10 * (p - 1));
}
static u32 port_neutral(u32 v) {
    return v & ~((1u << 1) | (0x7Fu << 17) | (1u << 16));
}
static Dev *root_dev(Hc *h, int port) {
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].hc == h && devs[i].port == port && devs[i].parent < 0)
            return &devs[i];
    return 0;
}
static void port_attach(Hc *h, int p) {
    volatile u32 *ps = portsc(h, p);
    u32 v = *ps;
    if (!(v & 1) || root_dev(h, p))
        return;
    if (!(v & 2)) {
        if (h->usb3[p]) {
            for (int i = 0; i < 30 && !(*ps & 2); i++)
                msleep(10);
        }
        if (!(*ps & 2)) {
            *ps = port_neutral(*ps) | (1u << 4);
            for (int i = 0; i < 50 && !(*ps & (1u << 21)); i++)
                msleep(10);
            *ps = port_neutral(*ps) | (1u << 21);
        }
        msleep(20);
    }
    v = *ps;
    if (!(v & 1) || !(v & 2))
        return;
    int sp = (int)((v >> 10) & 15);
    if (sp > 4)
        sp = 4;
    if (!sp)
        sp = 1;
    enumerate(h, p, sp, 0, 0, -1, 0, 0, 0);
}
static void port_change(Hc *h, int p) {
    volatile u32 *ps = portsc(h, p);
    u32 v = *ps;
    *ps = port_neutral(v) | (v & (0x7Fu << 17));
    if (!(v & (1u << 17)))
        return;
    Dev *d = root_dev(h, p);
    if (!(v & 1)) {
        if (d)
            detach_tree(d);
        return;
    }
    if (!d) {
        msleep(100);
        port_attach(h, p);
    }
}
static void hub_poll(Dev *hub) {
    int me = (int)(hub - devs);
    for (int p = 1; p <= hub->nports; p++) {
        u8 st[4];
        if (ctrl(hub, 0xA3, 0, 0, (u16)p, 4, st))
            return;
        u16 s = (u16)(st[0] | st[1] << 8), c = (u16)(st[2] | st[3] << 8);
        if (c & 1)
            ctrl(hub, 0x23, 1, 16, (u16)p, 0, 0);
        Dev *child = 0;
        for (int i = 0; i < MAXD; i++)
            if (devs[i].used && devs[i].parent == me && devs[i].pport == p)
                child = &devs[i];
        if (!(s & 1)) {
            if (child)
                detach_tree(child);
            continue;
        }
        if (child || hub->depth >= 4)
            continue;
        ctrl(hub, 0x23, 3, 4, (u16)p, 0, 0);
        int ok = 0;
        for (int i = 0; i < 30; i++) {
            msleep(10);
            if (ctrl(hub, 0xA3, 0, 0, (u16)p, 4, st))
                return;
            s = (u16)(st[0] | st[1] << 8);
            if (!(s & 0x10) && (s & 2)) {
                ok = 1;
                break;
            }
        }
        ctrl(hub, 0x23, 1, 20, (u16)p, 0, 0);
        if (!ok)
            continue;
        msleep(20);
        int sp;
        if (hub->speed >= 4)
            sp = 4;
        else if (s & 0x200)
            sp = 2;
        else if (s & 0x400)
            sp = 3;
        else
            sp = 1;
        int tts = hub->tt_slot, ttp = hub->tt_port;
        if (sp < 3 && hub->speed == 3) {
            tts = hub->slot;
            ttp = p;
        }
        int route = hub->route | ((p > 15 ? 15 : p) << (4 * hub->depth));
        enumerate(hub->hc, hub->port, sp, route, hub->depth + 1, me, p, tts, ttp);
    }
}

/* ---------------- arranque del controlador ---------------- */

static int hc_start(Hc *h, int b, int dv, int f, u32 id) {
    u32 bar = pci_rd(b, dv, f, 0x10);
    if (bar & 1)
        return -1;
    u64 a = bar & ~0xFu;
    if ((bar & 6) == 4)
        a |= (u64)pci_rd(b, dv, f, 0x14) << 32;
    if (!a)
        return -1;
    pci_wr(b, dv, f, 4, pci_rd(b, dv, f, 4) | 6);
    if ((id & 0xFFFF) == 0x8086) {
        pci_wr(b, dv, f, 0xD8, pci_rd(b, dv, f, 0xDC));
        pci_wr(b, dv, f, 0xD0, pci_rd(b, dv, f, 0xD4));
    }
    if (a + 0x20000 > (16ull << 30)) {
        if (!viru_mmio_map || !viru_mmio_map(a, 0x20000))
            return -1;
    }
    volatile u8 *cap = (volatile u8 *)(uintptr_t)a;
    h->cap = cap;
    h->op = cap + (cap[0]);
    u32 hcs1 = r32(cap, 4), hcs2 = r32(cap, 8), hcc = r32(cap, 0x10);
    h->nslots = (int)(hcs1 & 0xFF);
    h->nports = (int)(hcs1 >> 24);
    h->csz = (hcc & 4) ? 64 : 32;
    h->db = (volatile u32 *)(cap + (r32(cap, 0x14) & ~3u));
    h->rt = cap + (r32(cap, 0x18) & ~0x1Fu);
    memset(h->usb3, 0, sizeof h->usb3);
    u32 xo = (hcc >> 16) * 4;
    for (int guard = 0; xo && guard < 64; guard++) {
        u32 v = r32(cap, (int)xo);
        int cid = (int)(v & 0xFF);
        if (cid == 1) {
            if (v & (1u << 16)) {
                w32(cap, (int)xo, v | (1u << 24));
                for (int i = 0; i < 100 && (r32(cap, (int)xo) & (1u << 16)); i++)
                    msleep(10);
                if (r32(cap, (int)xo) & (1u << 16))
                    w32(cap, (int)xo, (r32(cap, (int)xo) & ~(1u << 16)) | (1u << 24));
            }
            u32 c = r32(cap, (int)xo + 4);
            w32(cap, (int)xo + 4, (c & 0x000E1FEEu) | 0xE0000000u);
        } else if (cid == 2) {
            int major = (int)(v >> 24);
            u32 p2 = r32(cap, (int)xo + 8);
            int off = (int)(p2 & 0xFF), cnt = (int)((p2 >> 8) & 0xFF);
            for (int p = off; p < off + cnt && p < 256; p++)
                h->usb3[p] = major >= 3;
        }
        u32 nx = (v >> 8) & 0xFF;
        if (!nx)
            break;
        xo += nx * 4;
    }
    if (!(r32(h->op, 4) & 1)) {
        w32(h->op, 0, r32(h->op, 0) & ~1u);
        for (int i = 0; i < 50 && !(r32(h->op, 4) & 1); i++)
            msleep(2);
    }
    w32(h->op, 0, r32(h->op, 0) | 2);
    msleep(2);
    int ok = 0;
    for (int i = 0; i < 100; i++) {
        if (!(r32(h->op, 0) & 2) && !(r32(h->op, 4) & (1u << 11))) {
            ok = 1;
            break;
        }
        msleep(10);
    }
    if (!ok)
        return -2;
    int k = h->idx;
    h->dcbaa = dcbaas[k];
    memset(h->dcbaa, 0, 256 * 8);
    int nsp = (int)(((hcs2 >> 27) & 0x1F) | (((hcs2 >> 21) & 0x1F) << 5));
    if (nsp) {
        if (!sp_pool)
            sp_pool = amalloc((size_t)SP_PAGES * 4096, 4096);
        if (!sp_pool || sp_used + nsp > SP_PAGES)
            return -3;
        for (int i = 0; i < nsp; i++) {
            memset(sp_pool[sp_used], 0, 4096);
            spa[k][i] = pa(sp_pool[sp_used++]);
        }
        h->dcbaa[0] = pa(spa[k]);
    }
    w32(h->op, 0x38, (u32)(h->nslots > 255 ? 255 : h->nslots));
    w64(h->op, 0x30, pa(h->dcbaa));
    ring_init(&h->cr, cmdring[k]);
    w64(h->op, 0x18, pa(cmdring[k]) | 1);
    h->ev = evring[k];
    memset(h->ev, 0, sizeof(Trb) * RN);
    h->ei = 0;
    h->ecyc = 1;
    erst[k][0] = pa(h->ev);
    erst[k][1] = RN;
    w32(h->rt, 0x20 + 0x08, 1);
    w64(h->rt, 0x20 + 0x18, pa(h->ev));
    w64(h->rt, 0x20 + 0x10, pa(erst[k]));
    w32(h->rt, 0x20, 1);
    w32(h->op, 0, 1);
    for (int i = 0; i < 50 && (r32(h->op, 4) & 1); i++)
        msleep(2);
    if (hcc & 8)
        for (int p = 1; p <= h->nports; p++)
            if (!(*portsc(h, p) & (1u << 9)))
                *portsc(h, p) = port_neutral(*portsc(h, p)) | (1u << 9);
    msleep(50);
    for (int p = 1; p <= h->nports; p++)
        if (*portsc(h, p) & 1)
            port_attach(h, p);
    for (int p = 1; p <= h->nports; p++)
        *portsc(h, p) = port_neutral(*portsc(h, p)) | (*portsc(h, p) & (0x7Fu << 17));
    memset(h->port_chg, 0, sizeof h->port_chg);
    return 0;
}

int usb_init(void) {
    for (int i = 0; i < MAXD; i++)
        devs[i].used = 0;
    for (int b = 0; b < 256 && nhc < MAXHC; b++)
        for (int dv = 0; dv < 32 && nhc < MAXHC; dv++)
            for (int f = 0; f < 8 && nhc < MAXHC; f++) {
                u32 id = pci_rd(b, dv, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) {
                    if (f == 0)
                        break;
                    continue;
                }
                u32 cl = pci_rd(b, dv, f, 8);
                if ((cl >> 8) == 0x0C0330) {
                    if (pools()) {
                        k_strcpy(info, "USB: falta memoria", sizeof info);
                        return -1;
                    }
                    Hc *h = &hcs[nhc];
                    memset(h, 0, sizeof *h);
                    h->idx = nhc;
                    int r = hc_start(h, b, dv, f, id);
                    if (r == 0)
                        nhc++;
                    else
                        kprintf("[usb] controlador %x:%x no arranco (%d)\n", id & 0xFFFF, id >> 16, r);
                }
                if (f == 0 && !(pci_rd(b, dv, 0, 0x0C) & 0x800000))
                    break;
            }
    if (!nhc) {
        k_strcpy(info, "No se encontro controlador USB 3 (xHCI)", sizeof info);
        return -1;
    }
    for (int r = 0; r < 2; r++)
        for (int i = 0; i < MAXD; i++)
            if (devs[i].used && devs[i].ready && devs[i].kind == USB_HUB && devs[i].nports)
                hub_poll(&devs[i]);
    int n = 0;
    for (int i = 0; i < MAXD; i++)
        n += devs[i].used;
    char *p = info;
    k_strcpy(p, "USB listo: ", sizeof info);
    int l = k_strlen(info);
    info[l++] = (char)('0' + nhc);
    k_strcpy(info + l, nhc == 1 ? " controlador" : " controladores", (int)sizeof info - l);
    (void)n;
    return 0;
}

static u32 last_poll;
void usb_poll(void) {
    if (!nhc)
        return;
    for (int k = 0; k < nhc; k++) {
        Hc *h = &hcs[k];
        ev_pump(h);
        for (int w = 0; w < 8; w++) {
            u32 m = h->port_chg[w];
            if (!m)
                continue;
            h->port_chg[w] = 0;
            for (int b = 0; b < 32; b++)
                if (m & (1u << b)) {
                    int p = w * 32 + b;
                    if (p >= 1 && p <= h->nports)
                        port_change(h, p);
                }
        }
    }
    u32 now = kticks();
    for (int i = 0; i < MAXD; i++) {
        Dev *d = &devs[i];
        if (!d->used || !d->ready || d->kind != USB_TECLADO || !d->rep_sc)
            continue;
        if ((int)(now - d->rep_t) > 50 && (int)(now - d->rep_last) >= 3) {
            d->rep_last = now;
            send_sc((u16)d->rep_sc, 0);
        }
    }
    if ((int)(now - last_poll) < 100)
        return;
    last_poll = now;
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].ready && devs[i].kind == USB_HUB && devs[i].nports)
            hub_poll(&devs[i]);
}

const char *usb_desc(void) {
    return info;
}
int usb_count(void) {
    int n = 0;
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].ready && devs[i].kind != USB_HUB)
            n++;
    return n;
}
static Dev *nth(int i) {
    for (int k = 0; k < MAXD; k++)
        if (devs[k].used && devs[k].ready && devs[k].kind != USB_HUB && i-- == 0)
            return &devs[k];
    return 0;
}
const char *usb_name(int i) {
    Dev *d = nth(i);
    return d ? d->name : "";
}
int usb_kind(int i) {
    Dev *d = nth(i);
    return d ? d->kind : 0;
}
int usb_disk_count(void) {
    int n = 0;
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].ready && devs[i].kind == USB_MEMORIA)
            n++;
    return n;
}
int usb_disk_id(int k) {
    for (int i = 0; i < MAXD; i++)
        if (devs[i].used && devs[i].ready && devs[i].kind == USB_MEMORIA && k-- == 0)
            return i;
    return -1;
}
uint64_t usb_disk_sectors(int id) {
    if (id < 0 || id >= MAXD || !devs[id].used || devs[id].kind != USB_MEMORIA)
        return 0;
    return devs[id].nblk;
}
int usb_disk_read(int id, uint32_t lba, uint32_t n, void *buf) {
    if (id < 0 || id >= MAXD || !devs[id].used || !devs[id].ready || devs[id].kind != USB_MEMORIA)
        return -1;
    Dev *d = &devs[id];
    u8 *o = buf;
    while (n) {
        u32 c = n > 128 ? 128 : n;
        if ((u64)lba + c > d->nblk)
            return -1;
        u8 cmd[10] = {0x28, 0, (u8)(lba >> 24), (u8)(lba >> 16), (u8)(lba >> 8), (u8)lba, 0, (u8)(c >> 8), (u8)c, 0};
        int r = -1;
        for (int t = 0; t < 3 && r; t++)
            r = scsi(d, cmd, 10, o, c * 512, 1);
        if (r)
            return -1;
        o += c * 512;
        lba += c;
        n -= c;
    }
    return 0;
}
int usb_disk_write(int id, uint32_t lba, uint32_t n, const void *buf) {
    if (id < 0 || id >= MAXD || !devs[id].used || !devs[id].ready || devs[id].kind != USB_MEMORIA)
        return -1;
    Dev *d = &devs[id];
    const u8 *o = buf;
    while (n) {
        u32 c = n > 128 ? 128 : n;
        if ((u64)lba + c > d->nblk)
            return -1;
        u8 cmd[10] = {0x2A, 0, (u8)(lba >> 24), (u8)(lba >> 16), (u8)(lba >> 8), (u8)lba, 0, (u8)(c >> 8), (u8)c, 0};
        int r = -1;
        for (int t = 0; t < 3 && r; t++)
            r = scsi(d, cmd, 10, (void *)o, c * 512, 0);
        if (r)
            return -1;
        o += c * 512;
        lba += c;
        n -= c;
    }
    return 0;
}
uint32_t usb_disk_gen(void) {
    return disk_gen;
}
int usb_storage_sync(char *msg, int max);
int usb_storage_flush(char *msg, int max, int force);
#include "fs.h"
static void tree(FsNode *d, int dep) {
    for (FsNode *c = d->child; c; c = c->next) {
        for (int i = 0; i < dep; i++)
            kprintf("  ");
        kprintf("%s%s", c->name, c->dir ? "/" : "");
        if (!c->dir)
            kprintf("  (%d bytes)", c->size);
        kprintf("\n");
        if (c->dir && dep < 6)
            tree(c, dep + 1);
    }
}
int usb_cmd(char *line) {
    if (!k_startswith(line, "usb"))
        return 0;
    if (!k_strcmp(line, "usb montar")) {
        char m[96];
        usb_storage_sync(m, sizeof m);
        kprintf("%s\n", m[0] ? m : "Sin cambios");
        return 1;
    }
    if (!k_strcmp(line, "usb guardar") || !k_strcmp(line, "usb prueba")) {
        if (line[4] == 'p') {
            FsNode *u = fs_find(fs_root(), "USB");
            FsNode *m = u ? u->child : 0;
            while (m && m->name[0] == '.')
                m = m->next;
            if (!m) {
                kprintf("No hay memoria montada\n");
                return 1;
            }
            int bign = 300000;
            char *big = kmalloc((size_t)bign);
            if (!big)
                return 1;
            for (int i = 0; i < bign; i++)
                big[i] = (char)('a' + i % 26);
            FsNode *d = fs_mkdir(m, "Carpeta nueva ñandú");
            if (d) {
                fs_create(d, "dentro de la carpeta.txt", "hola carpeta\n", 13);
                FsNode *sd = fs_mkdir(d, "sub");
                if (sd)
                    fs_create(sd, "x.txt", "x\n", 2);
            }
            fs_create(m, "Archivo grande.bin", big, bign);
            kfree(big);
            FsNode *h = fs_find(m, "hola.txt");
            if (h)
                fs_write(h, "texto cambiado desde Viru OS\n", 29);
            FsNode *fo = fs_find(m, "Fotos");
            FsNode *lf = fo ? fs_find(fo, "archivo con nombre largo.txt") : 0;
            if (lf)
                fs_remove(lf);
        }
        char msg[120];
        int r = usb_storage_flush(msg, sizeof msg, 1);
        kprintf("%s\n", r ? msg : "Sin cambios");
        return 1;
    }
    if (!k_strcmp(line, "usb archivos")) {
        FsNode *u = fs_find(fs_root(), "USB");
        if (u)
            tree(u, 1);
        else
            kprintf("No hay memorias USB montadas\n");
        return 1;
    }
    kprintf("%s\n", info);
    static const char *K[5] = {"otro", "teclado", "raton", "memoria", "hub"};
    for (int i = 0; i < MAXD; i++) {
        Dev *d = &devs[i];
        if (!d->used)
            continue;
        kprintf("  puerto %d  %s: %s", d->port, K[d->kind], d->name);
        if (d->kind == USB_MEMORIA)
            kprintf("  (%u MB)", (unsigned)(d->nblk / 2048));
        kprintf("\n");
    }
    return 1;
}
#endif
