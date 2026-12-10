#include "viru.h"
#include "imagen.h"
#include "zip.h"

static uint32_t im_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint32_t im_le32(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int iabs_(int v) {
    return v < 0 ? -v : v;
}
static uint32_t blend(int r, int g, int b, int a, uint32_t f) {
    if (a >= 255)
        return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    int fr = (f >> 16) & 255, fg = (f >> 8) & 255, fb = f & 255;
    r = (r * a + fr * (255 - a)) / 255;
    g = (g * a + fg * (255 - a)) / 255;
    b = (b * a + fb * (255 - a)) / 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
#define MAXPX (4096 * 4096)

static uint32_t *png_decode(const uint8_t *d, int n, int *ow, int *oh, uint32_t fondo) {
    if (n < 33 || im_be32(d + 12) != 0x49484452u)
        return 0;
    int w = (int)im_be32(d + 16), h = (int)im_be32(d + 20), bd = d[24], ct = d[25], il = d[28];
    if (w <= 0 || h <= 0 || (long long)w * h > MAXPX || bd != 8 || il)
        return 0;
    int ch = ct == 0 ? 1 : ct == 2 ? 3
                       : ct == 3   ? 1
                       : ct == 4   ? 2
                       : ct == 6   ? 4
                                   : 0;
    if (!ch)
        return 0;
    uint8_t pal[256 * 3];
    uint8_t trn[256];
    memset(pal, 0, sizeof pal);
    memset(trn, 255, sizeof trn);
    int zl = 0;
    for (int p = 8; p + 12 <= n;) {
        int L = (int)im_be32(d + p);
        uint32_t t = im_be32(d + p + 4);
        if (L < 0 || p + 12 + L > n)
            break;
        if (t == 0x49444154u)
            zl += L;
        else if (t == 0x504C5445u) {
            for (int i = 0; i < L && i < 768; i++)
                pal[i] = d[p + 8 + i];
        } else if (t == 0x74524E53u && ct == 3) {
            for (int i = 0; i < L && i < 256; i++)
                trn[i] = d[p + 8 + i];
        } else if (t == 0x49454E44u)
            break;
        p += 12 + L;
    }
    if (zl < 3)
        return 0;
    uint8_t *z = kmalloc((size_t)zl);
    if (!z)
        return 0;
    int k = 0;
    for (int p = 8; p + 12 <= n;) {
        int L = (int)im_be32(d + p);
        uint32_t t = im_be32(d + p + 4);
        if (L < 0 || p + 12 + L > n)
            break;
        if (t == 0x49444154u) {
            memcpy(z + k, d + p + 8, (size_t)L);
            k += L;
        }
        if (t == 0x49454E44u)
            break;
        p += 12 + L;
    }
    int stride = w * ch, rawn = (stride + 1) * h;
    uint8_t *raw = kmalloc((size_t)rawn);
    if (!raw) {
        kfree(z);
        return 0;
    }
    int got = viru_inflate(z + 2, zl - 2, raw, rawn);
    kfree(z);
    if (got < rawn) {
        kfree(raw);
        return 0;
    }
    uint32_t *px = kmalloc((size_t)w * h * 4);
    if (!px) {
        kfree(raw);
        return 0;
    }
    uint8_t *prev = 0;
    for (int y = 0; y < h; y++) {
        uint8_t *r = raw + y * (stride + 1), f = r[0];
        uint8_t *c = r + 1;
        for (int i = 0; i < stride; i++) {
            int a = i >= ch ? c[i - ch] : 0, b = prev ? prev[i] : 0, cc = (prev && i >= ch) ? prev[i - ch] : 0, v = c[i];
            switch (f) {
                case 1:
                    v += a;
                    break;
                case 2:
                    v += b;
                    break;
                case 3:
                    v += (a + b) / 2;
                    break;
                case 4: {
                    int p = a + b - cc, pa = iabs_(p - a), pb = iabs_(p - b), pc = iabs_(p - cc);
                    v += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : cc);
                } break;
            }
            c[i] = (uint8_t)v;
        }
        uint32_t *o = px + y * w;
        for (int x = 0; x < w; x++) {
            const uint8_t *s = c + x * ch;
            switch (ct) {
                case 0:
                    o[x] = blend(s[0], s[0], s[0], 255, fondo);
                    break;
                case 2:
                    o[x] = blend(s[0], s[1], s[2], 255, fondo);
                    break;
                case 3:
                    o[x] = blend(pal[s[0] * 3], pal[s[0] * 3 + 1], pal[s[0] * 3 + 2], trn[s[0]], fondo);
                    break;
                case 4:
                    o[x] = blend(s[0], s[0], s[0], s[1], fondo);
                    break;
                default:
                    o[x] = blend(s[0], s[1], s[2], s[3], fondo);
            }
        }
        prev = c;
    }
    kfree(raw);
    *ow = w;
    *oh = h;
    return px;
}
static uint32_t *bmp_decode(const uint8_t *d, int n, int *ow, int *oh) {
    if (n < 54 || d[0] != 'B' || d[1] != 'M')
        return 0;
    uint32_t off = im_le32(d + 10);
    int w = (int)im_le32(d + 18), h = (int)im_le32(d + 22), bpp = d[28] | (d[29] << 8), comp = (int)im_le32(d + 30);
    int top = h < 0;
    if (top)
        h = -h;
    if (w <= 0 || h <= 0 || (long long)w * h > MAXPX || (bpp != 24 && bpp != 32) || (comp != 0 && comp != 3))
        return 0;
    int rs = ((w * bpp / 8) + 3) & ~3;
    if ((long long)off + (long long)rs * h > n)
        return 0;
    uint32_t *px = kmalloc((size_t)w * h * 4);
    if (!px)
        return 0;
    for (int y = 0; y < h; y++) {
        const uint8_t *r = d + off + (size_t)(top ? y : h - 1 - y) * rs;
        uint32_t *o = px + y * w;
        for (int x = 0; x < w; x++) {
            const uint8_t *s = r + x * (bpp / 8);
            o[x] = ((uint32_t)s[2] << 16) | ((uint32_t)s[1] << 8) | s[0];
        }
    }
    *ow = w;
    *oh = h;
    return px;
}
#include "imagen_jpg.inc"

uint32_t *img_decode(const uint8_t *d, int n, int *w, int *h, uint32_t fondo) {
    if (!d || n < 8)
        return 0;
    if (d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G')
        return png_decode(d, n, w, h, fondo);
    if (d[0] == 'B' && d[1] == 'M')
        return bmp_decode(d, n, w, h);
    if (d[0] == 0xff && d[1] == 0xd8)
        return jpg_decode(d, n, w, h);
    if (d[0] == 'G' && d[1] == 'I' && d[2] == 'F') {
        uint32_t *f[1];
        uint16_t dl[1];
        return img_gif_frames(d, n, w, h, f, dl, 1) == 1 ? f[0] : 0;
    }
    return 0;
}

static uint32_t crc_t[256];
static int crc_ok;
static uint32_t crc32_(uint32_t c, const uint8_t *p, int n) {
    if (!crc_ok) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++)
                v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_t[i] = v;
        }
        crc_ok = 1;
    }
    c = ~c;
    for (int i = 0; i < n; i++)
        c = crc_t[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}
uint8_t *img_png_encode(const uint32_t *px, int w, int h, int stride, int *len) {
    int rs = w * 3 + 1, raw = rs * h, nb = (raw + 65534) / 65535, zl = 2 + raw + nb * 5 + 4, tot = 8 + 25 + 12 + zl + 12;
    uint8_t *o = kmalloc((size_t)tot);
    if (!o)
        return 0;
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    memcpy(o, sig, 8);
    uint8_t *p = o + 8;
    put32(p, 13);
    memcpy(p + 4, "IHDR", 4);
    put32(p + 8, (uint32_t)w);
    put32(p + 12, (uint32_t)h);
    p[16] = 8;
    p[17] = 2;
    p[18] = 0;
    p[19] = 0;
    p[20] = 0;
    put32(p + 21, crc32_(0, p + 4, 17));
    p += 25;
    put32(p, (uint32_t)zl);
    memcpy(p + 4, "IDAT", 4);
    uint8_t *z = p + 8, *q = z;
    *q++ = 0x78;
    *q++ = 0x01;
    uint32_t a1 = 1, a2 = 0;
    int left = raw, row = 0, col = 0;
    while (left > 0) {
        int L = left > 65535 ? 65535 : left;
        left -= L;
        *q++ = (uint8_t)(left ? 0 : 1);
        *q++ = (uint8_t)L;
        *q++ = (uint8_t)(L >> 8);
        *q++ = (uint8_t)~L;
        *q++ = (uint8_t)(~L >> 8);
        for (int i = 0; i < L; i++) {
            uint8_t v;
            if (col == 0)
                v = 0;
            else {
                int x = (col - 1) / 3, ch = (col - 1) % 3;
                uint32_t c = px[row * stride + x];
                v = (uint8_t)(ch == 0 ? c >> 16 : ch == 1 ? c >> 8
                                                          : c);
            }
            *q++ = v;
            a1 = (a1 + v) % 65521;
            a2 = (a2 + a1) % 65521;
            if (++col == rs) {
                col = 0;
                row++;
            }
        }
    }
    put32(q, (a2 << 16) | a1);
    q += 4;
    put32(q, crc32_(0, p + 4, 4 + zl));
    q += 4;
    put32(q, 0);
    memcpy(q + 4, "IEND", 4);
    put32(q + 8, crc32_(0, q + 4, 4));
    q += 12;
    *len = (int)(q - o);
    return o;
}
