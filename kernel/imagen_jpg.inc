static const uint8_t JZZ[64 + 15] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63};
static const int16_t JIDCT[64] = {1448, 2009, 1892, 1703, 1448, 1138, 784, 400, 1448, 1703, 784, -400, -1448, -2009, -1892, -1138, 1448, 1138, -784, -2009, -1448, 400, 1892, 1703, 1448, 400, -1892, -1138, 1448, 1703, -784, -2009, 1448, -400, -1892, 1138, 1448, -1703, -784, 2009, 1448, -1138, -784, 2009, -1448, -400, 1892, -1703, 1448, -1703, 784, 400, -1448, 2009, -1892, 1138, 1448, -2009, 1892, -1703, 1448, -1138, 784, -400};

typedef struct {
    uint8_t fast[512];
    uint16_t code[256];
    uint8_t vals[256];
    uint8_t size[257];
    uint32_t maxcode[18];
    int delta[17];
} JHuff;

typedef struct {
    int id, h, v, tq, hd, ha, pred, bw, bh;
    int16_t *coef;
    uint8_t *pix;
} JComp;

typedef struct {
    const uint8_t *p, *e;
    uint32_t cb;
    int cn, marker, nomore;
    uint16_t q[4][64];
    JHuff hdc[4], hac[4];
    JComp c[4];
    int nc, w, h, hmax, vmax, mcux, mcuy, prog, dri, eob;
    int ss, se, ah, al, ns, sc[4];
} JDec;

static int jh_build(JHuff *h, const uint8_t *cnt) {
    int k = 0, code = 0;
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < cnt[i]; j++) {
            if (k >= 256)
                return -1;
            h->size[k++] = (uint8_t)(i + 1);
        }
    h->size[k] = 0;
    k = 0;
    for (int j = 1; j <= 16; j++) {
        h->delta[j] = k - code;
        while (h->size[k] == j)
            h->code[k++] = (uint16_t)code++;
        if (code - 1 >= (1 << j))
            return -1;
        h->maxcode[j] = (uint32_t)code << (16 - j);
        code <<= 1;
    }
    h->maxcode[17] = 0xffffffffu;
    memset(h->fast, 255, sizeof h->fast);
    for (int i = 0; i < k; i++) {
        int s = h->size[i];
        if (s <= 9) {
            int c = h->code[i] << (9 - s), m = 1 << (9 - s);
            for (int j = 0; j < m; j++)
                h->fast[c + j] = (uint8_t)i;
        }
    }
    return 0;
}

static void j_grow(JDec *j) {
    while (j->cn <= 24) {
        int b = 0;
        if (!j->nomore) {
            if (j->p < j->e) {
                b = *j->p++;
                if (b == 0xff) {
                    int c = j->p < j->e ? *j->p : 0xd9;
                    if (c == 0)
                        j->p++;
                    else {
                        j->marker = c;
                        j->nomore = 1;
                        j->p--;
                        b = 0;
                    }
                }
            } else
                j->nomore = 1;
        }
        j->cb |= (uint32_t)b << (24 - j->cn);
        j->cn += 8;
    }
}

static int j_dec(JDec *j, JHuff *h) {
    if (j->cn < 16)
        j_grow(j);
    int k = h->fast[(j->cb >> 23) & 511];
    if (k < 255) {
        int s = h->size[k];
        j->cb <<= s;
        j->cn -= s;
        return h->vals[k];
    }
    uint32_t t = j->cb >> 16;
    for (k = 10; k < 17; k++)
        if (t < h->maxcode[k])
            break;
    if (k == 17)
        return -1;
    int c = (int)((j->cb >> (32 - k)) & ((1u << k) - 1)) + h->delta[k];
    if (c < 0 || c > 255)
        return -1;
    j->cb <<= k;
    j->cn -= k;
    return h->vals[c];
}

static int j_bits(JDec *j, int n) {
    if (!n)
        return 0;
    if (j->cn < n)
        j_grow(j);
    int v = (int)(j->cb >> (32 - n));
    j->cb <<= n;
    j->cn -= n;
    return v;
}

static int j_ext(JDec *j, int n) {
    if (!n)
        return 0;
    int v = j_bits(j, n);
    return v < (1 << (n - 1)) ? v - (1 << n) + 1 : v;
}

static int j_block(JDec *j, JComp *c, int16_t *b) {
    if (!j->prog) {
        int t = j_dec(j, &j->hdc[c->hd]);
        if (t < 0 || t > 16)
            return -1;
        c->pred += j_ext(j, t);
        b[0] = (int16_t)c->pred;
        for (int k = 1; k < 64;) {
            int rs = j_dec(j, &j->hac[c->ha]);
            if (rs < 0)
                return -1;
            int r = rs >> 4, s = rs & 15;
            if (!s) {
                if (r != 15)
                    break;
                k += 16;
            } else {
                k += r;
                if (k > 63)
                    return -1;
                b[JZZ[k++]] = (int16_t)j_ext(j, s);
            }
        }
        return 0;
    }
    if (j->ss == 0) {
        if (j->ah == 0) {
            int t = j_dec(j, &j->hdc[c->hd]);
            if (t < 0 || t > 16)
                return -1;
            c->pred += j_ext(j, t);
            b[0] = (int16_t)(c->pred * (1 << j->al));
        } else if (j_bits(j, 1))
            b[0] = (int16_t)(b[0] + (1 << j->al));
        return 0;
    }
    if (j->ah == 0) {
        if (j->eob) {
            j->eob--;
            return 0;
        }
        for (int k = j->ss; k <= j->se;) {
            int rs = j_dec(j, &j->hac[c->ha]);
            if (rs < 0)
                return -1;
            int r = rs >> 4, s = rs & 15;
            if (!s) {
                if (r < 15) {
                    j->eob = (1 << r) - 1;
                    if (r)
                        j->eob += j_bits(j, r);
                    break;
                }
                k += 16;
            } else {
                k += r;
                if (k > 63)
                    return -1;
                b[JZZ[k++]] = (int16_t)(j_ext(j, s) * (1 << j->al));
            }
        }
        return 0;
    }
    int bit = 1 << j->al;
    if (j->eob) {
        j->eob--;
        for (int k = j->ss; k <= j->se; k++) {
            int16_t *p = &b[JZZ[k]];
            if (*p && j_bits(j, 1) && !(*p & bit))
                *p = (int16_t)(*p > 0 ? *p + bit : *p - bit);
        }
        return 0;
    }
    int k = j->ss;
    do {
        int rs = j_dec(j, &j->hac[c->ha]);
        if (rs < 0)
            return -1;
        int s = rs & 15, r = rs >> 4;
        if (!s) {
            if (r < 15) {
                j->eob = (1 << r) - 1;
                if (r)
                    j->eob += j_bits(j, r);
                r = 64;
            }
        } else {
            if (s != 1)
                return -1;
            s = j_bits(j, 1) ? bit : -bit;
        }
        while (k <= j->se) {
            int16_t *p = &b[JZZ[k++]];
            if (*p) {
                if (j_bits(j, 1) && !(*p & bit))
                    *p = (int16_t)(*p > 0 ? *p + bit : *p - bit);
            } else {
                if (r == 0) {
                    *p = (int16_t)s;
                    break;
                }
                --r;
            }
        }
    } while (k <= j->se);
    return 0;
}

static int j_restart(JDec *j) {
    while (!j->nomore) {
        j->cn = 0;
        j->cb = 0;
        j_grow(j);
    }
    if (j->marker < 0xd0 || j->marker > 0xd7)
        return -1;
    j->p += 2;
    j->marker = 0;
    j->nomore = 0;
    j->cb = 0;
    j->cn = 0;
    j->eob = 0;
    for (int i = 0; i < j->nc; i++)
        j->c[i].pred = 0;
    return 0;
}

static int j_scan(JDec *j) {
    j->cb = 0;
    j->cn = 0;
    j->marker = 0;
    j->nomore = 0;
    j->eob = 0;
    for (int i = 0; i < j->nc; i++)
        j->c[i].pred = 0;
    int todo = j->dri ? j->dri : 0x7fffffff;
    if (j->ns == 1) {
        JComp *c = &j->c[j->sc[0]];
        int bw = (((j->w * c->h + j->hmax - 1) / j->hmax) + 7) >> 3, bh = (((j->h * c->v + j->vmax - 1) / j->vmax) + 7) >> 3;
        for (int y = 0; y < bh; y++)
            for (int x = 0; x < bw; x++) {
                if (j_block(j, c, c->coef + ((long)y * c->bw + x) * 64))
                    return -1;
                if (--todo <= 0) {
                    if (j_restart(j))
                        return 0;
                    todo = j->dri;
                }
            }
        return 0;
    }
    for (int my = 0; my < j->mcuy; my++)
        for (int mx = 0; mx < j->mcux; mx++) {
            for (int s = 0; s < j->ns; s++) {
                JComp *c = &j->c[j->sc[s]];
                for (int yy = 0; yy < c->v; yy++)
                    for (int xx = 0; xx < c->h; xx++) {
                        int bx = mx * c->h + xx, by = my * c->v + yy;
                        if (j_block(j, c, c->coef + ((long)by * c->bw + bx) * 64))
                            return -1;
                    }
            }
            if (--todo <= 0) {
                if (j_restart(j))
                    return 0;
                todo = j->dri;
            }
        }
    return 0;
}

static void j_idct(const int16_t *in, const uint16_t *q, uint8_t *out, int stride) {
    int32_t r[64];
    for (int v = 0; v < 8; v++)
        for (int x = 0; x < 8; x++) {
            long long s = 0;
            for (int u = 0; u < 8; u++)
                if (in[v * 8 + u])
                    s += (long long)JIDCT[x * 8 + u] * in[v * 8 + u] * q[v * 8 + u];
            r[v * 8 + x] = (int32_t)((s + 2048) >> 12);
        }
    for (int x = 0; x < 8; x++)
        for (int y = 0; y < 8; y++) {
            long long s = 0;
            for (int v = 0; v < 8; v++)
                s += (long long)JIDCT[y * 8 + v] * r[v * 8 + x];
            int p = (int)((s + 2048) >> 12) + 128;
            out[y * stride + x] = (uint8_t)(p < 0 ? 0 : p > 255 ? 255 : p);
        }
}

static void j_free(JDec *j) {
    for (int i = 0; i < 4; i++) {
        if (j->c[i].coef)
            kfree(j->c[i].coef);
        if (j->c[i].pix)
            kfree(j->c[i].pix);
    }
}

static uint32_t *jpg_decode(const uint8_t *d, int n, int *ow, int *oh) {
    JDec *j = kmalloc(sizeof(JDec));
    if (!j)
        return 0;
    memset(j, 0, sizeof *j);
    uint32_t *px = 0;
    int p = 2, frame = 0;
    while (p + 4 <= n) {
        if (d[p] != 0xff) {
            p++;
            continue;
        }
        int m = d[p + 1];
        if (m == 0xff) {
            p++;
            continue;
        }
        if (m == 0xd9 || m == 0x01 || (m >= 0xd0 && m <= 0xd7)) {
            p += 2;
            if (m == 0xd9)
                break;
            continue;
        }
        int L = (d[p + 2] << 8) | d[p + 3];
        if (L < 2 || p + 2 + L > n)
            goto fail;
        const uint8_t *s = d + p + 4;
        int sl = L - 2;
        if (m == 0xdb) {
            for (int k = 0; k < sl;) {
                int pq = s[k] >> 4, tq = s[k] & 3;
                k++;
                for (int i = 0; i < 64 && k < sl; i++) {
                    int v = pq ? (s[k] << 8) | s[k + 1] : s[k];
                    k += pq ? 2 : 1;
                    j->q[tq][JZZ[i]] = (uint16_t)v;
                }
            }
        } else if (m == 0xc4) {
            for (int k = 0; k + 17 <= sl;) {
                int tc = s[k] >> 4, th = s[k] & 3, tot = 0;
                const uint8_t *cnt = s + k + 1;
                for (int i = 0; i < 16; i++)
                    tot += cnt[i];
                if (k + 17 + tot > sl || tot > 256)
                    goto fail;
                JHuff *h = tc ? &j->hac[th] : &j->hdc[th];
                if (jh_build(h, cnt))
                    goto fail;
                memcpy(h->vals, s + k + 17, (size_t)tot);
                k += 17 + tot;
            }
        } else if (m == 0xdd) {
            j->dri = (s[0] << 8) | s[1];
        } else if (m == 0xc0 || m == 0xc1 || m == 0xc2) {
            if (frame || s[0] != 8)
                goto fail;
            frame = 1;
            j->prog = m == 0xc2;
            j->h = (s[1] << 8) | s[2];
            j->w = (s[3] << 8) | s[4];
            j->nc = s[5];
            if (j->w <= 0 || j->h <= 0 || (long long)j->w * j->h > MAXPX / 2 || (j->nc != 1 && j->nc != 3))
                goto fail;
            j->hmax = j->vmax = 1;
            for (int i = 0; i < j->nc; i++) {
                JComp *c = &j->c[i];
                c->id = s[6 + i * 3];
                c->h = s[7 + i * 3] >> 4;
                c->v = s[7 + i * 3] & 15;
                c->tq = s[8 + i * 3] & 3;
                if (c->h < 1 || c->h > 4 || c->v < 1 || c->v > 4)
                    goto fail;
                if (c->h > j->hmax)
                    j->hmax = c->h;
                if (c->v > j->vmax)
                    j->vmax = c->v;
            }
            j->mcux = (j->w + 8 * j->hmax - 1) / (8 * j->hmax);
            j->mcuy = (j->h + 8 * j->vmax - 1) / (8 * j->vmax);
            for (int i = 0; i < j->nc; i++) {
                JComp *c = &j->c[i];
                c->bw = j->mcux * c->h;
                c->bh = j->mcuy * c->v;
                c->coef = kmalloc((size_t)c->bw * c->bh * 64 * 2);
                if (!c->coef)
                    goto fail;
                memset(c->coef, 0, (size_t)c->bw * c->bh * 64 * 2);
            }
        } else if (m == 0xda) {
            if (!frame)
                goto fail;
            j->ns = s[0];
            if (j->ns < 1 || j->ns > j->nc)
                goto fail;
            for (int i = 0; i < j->ns; i++) {
                int id = s[1 + i * 2], k;
                for (k = 0; k < j->nc; k++)
                    if (j->c[k].id == id)
                        break;
                if (k == j->nc)
                    goto fail;
                j->sc[i] = k;
                j->c[k].hd = s[2 + i * 2] >> 4 & 3;
                j->c[k].ha = s[2 + i * 2] & 3;
            }
            const uint8_t *t = s + 1 + j->ns * 2;
            j->ss = t[0];
            j->se = t[1] > 63 ? 63 : t[1];
            j->ah = t[2] >> 4;
            j->al = t[2] & 15;
            if (!j->prog) {
                j->ss = 0;
                j->se = 63;
                j->ah = j->al = 0;
            }
            j->p = d + p + 2 + L;
            j->e = d + n;
            if (j_scan(j))
                goto fail;
            const uint8_t *q = j->p;
            while (q + 1 < d + n && !(q[0] == 0xff && q[1] != 0 && !(q[1] >= 0xd0 && q[1] <= 0xd7)))
                q++;
            p = (int)(q - d);
            continue;
        } else if (m == 0xc3 || (m >= 0xc5 && m <= 0xcf && m != 0xc8 && m != 0xcc))
            goto fail;
        p += 2 + L;
    }
    if (!frame)
        goto fail;
    for (int i = 0; i < j->nc; i++) {
        JComp *c = &j->c[i];
        int st = c->bw * 8;
        c->pix = kmalloc((size_t)st * c->bh * 8);
        if (!c->pix)
            goto fail;
        for (int by = 0; by < c->bh; by++)
            for (int bx = 0; bx < c->bw; bx++)
                j_idct(c->coef + ((long)by * c->bw + bx) * 64, j->q[c->tq], c->pix + (long)by * 8 * st + bx * 8, st);
        kfree(c->coef);
        c->coef = 0;
    }
    px = kmalloc((size_t)j->w * j->h * 4);
    if (!px)
        goto fail;
    for (int y = 0; y < j->h; y++)
        for (int x = 0; x < j->w; x++) {
            int v[3];
            for (int i = 0; i < j->nc; i++) {
                JComp *c = &j->c[i];
                v[i] = c->pix[(long)(y * c->v / j->vmax) * c->bw * 8 + x * c->h / j->hmax];
            }
            int r, g, b;
            if (j->nc == 1)
                r = g = b = v[0];
            else {
                int cb = v[1] - 128, cr = v[2] - 128;
                r = v[0] + ((91881 * cr + 32768) >> 16);
                g = v[0] - ((22554 * cb + 46802 * cr - 32768) >> 16);
                b = v[0] + ((116130 * cb + 32768) >> 16);
                r = r < 0 ? 0 : r > 255 ? 255 : r;
                g = g < 0 ? 0 : g > 255 ? 255 : g;
                b = b < 0 ? 0 : b > 255 ? 255 : b;
            }
            px[(long)y * j->w + x] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    *ow = j->w;
    *oh = j->h;
    j_free(j);
    kfree(j);
    return px;
fail:
    j_free(j);
    kfree(j);
    return 0;
}

int img_gif_frames(const uint8_t *d, int n, int *ow, int *oh, uint32_t **fr, uint16_t *dl, int maxf) {
    if (n < 13 || d[0] != 'G' || d[1] != 'I' || d[2] != 'F')
        return 0;
    int W = d[6] | (d[7] << 8), H = d[8] | (d[9] << 8), gf = d[10];
    if (W <= 0 || H <= 0 || (long long)W * H > MAXPX / 4)
        return 0;
    uint8_t gct[768];
    memset(gct, 0, sizeof gct);
    int p = 13, gn = 0;
    if (gf & 0x80) {
        gn = 2 << (gf & 7);
        if (p + gn * 3 > n)
            return 0;
        memcpy(gct, d + p, (size_t)gn * 3);
        p += gn * 3;
    }
    uint32_t *cv = kmalloc((size_t)W * H * 4), *prev = 0;
    uint16_t *pre = kmalloc(4096 * 2);
    uint8_t *suf = kmalloc(4096), *stk = kmalloc(4097), *idx = 0;
    int nf = 0;
    if (!cv || !pre || !suf || !stk)
        goto out;
    memset(cv, 0, (size_t)W * H * 4);
    int disp = 0, tr = -1, delay = 10;
    long long budget = 64ll * 1024 * 1024;
    while (p < n && nf < maxf) {
        int b = d[p++];
        if (b == 0x3b)
            break;
        if (b == 0x21) {
            if (p >= n)
                break;
            int lab = d[p++];
            if (lab == 0xf9 && p + 5 < n && d[p] >= 4) {
                disp = (d[p + 1] >> 2) & 7;
                tr = (d[p + 1] & 1) ? d[p + 4] : -1;
                delay = d[p + 2] | (d[p + 3] << 8);
            }
            while (p < n && d[p])
                p += d[p] + 1;
            p++;
            continue;
        }
        if (b != 0x2c || p + 9 > n)
            break;
        int fx = d[p] | (d[p + 1] << 8), fy = d[p + 2] | (d[p + 3] << 8), fw = d[p + 4] | (d[p + 5] << 8), fh = d[p + 6] | (d[p + 7] << 8), lf = d[p + 8];
        p += 9;
        const uint8_t *pal = gct;
        uint8_t lct[768];
        if (lf & 0x80) {
            int ln = 2 << (lf & 7);
            if (p + ln * 3 > n)
                break;
            memcpy(lct, d + p, (size_t)ln * 3);
            pal = lct;
            p += ln * 3;
        }
        if (p >= n || fw <= 0 || fh <= 0)
            break;
        int mcs = d[p++];
        if (mcs < 2 || mcs > 11)
            break;
        if (idx)
            kfree(idx);
        idx = kmalloc((size_t)fw * fh);
        if (!idx)
            break;
        memset(idx, 0, (size_t)fw * fh);
        int clr = 1 << mcs, eoi = clr + 1, avail = clr + 2, csz = mcs + 1, old = -1, first = 0, o = 0, tot = fw * fh;
        uint32_t acc = 0;
        int nb = 0;
        for (int i = 0; i < clr; i++) {
            pre[i] = 0xffff;
            suf[i] = (uint8_t)i;
        }
        int blk = 0, done = 0;
        while (p < n && !done) {
            if (!blk) {
                blk = d[p++];
                if (!blk)
                    break;
                continue;
            }
            acc |= (uint32_t)d[p++] << nb;
            nb += 8;
            blk--;
            while (nb >= csz && !done) {
                int code = (int)(acc & ((1u << csz) - 1));
                acc >>= csz;
                nb -= csz;
                if (code == clr) {
                    csz = mcs + 1;
                    avail = clr + 2;
                    old = -1;
                    continue;
                }
                if (code == eoi) {
                    done = 1;
                    break;
                }
                if (old < 0) {
                    if (code >= clr)
                        continue;
                    if (o < tot)
                        idx[o++] = (uint8_t)code;
                    old = first = code;
                    continue;
                }
                int in = code, sp = 0;
                if (code >= avail) {
                    stk[sp++] = (uint8_t)first;
                    code = old;
                }
                while (code >= clr && sp < 4096) {
                    stk[sp++] = suf[code];
                    code = pre[code];
                }
                first = suf[code];
                stk[sp++] = (uint8_t)first;
                if (avail < 4096) {
                    pre[avail] = (uint16_t)old;
                    suf[avail] = (uint8_t)first;
                    avail++;
                    if (avail == (1 << csz) && csz < 12)
                        csz++;
                }
                old = in;
                while (sp && o < tot)
                    idx[o++] = stk[--sp];
            }
        }
        while (p < n && blk) {
            p += blk;
            blk = p < n ? d[p++] : 0;
        }
        if (done)
            while (p < n && d[p])
                p += d[p] + 1;
        if (p < n && d[p] == 0)
            p++;
        if (disp == 3) {
            if (!prev)
                prev = kmalloc((size_t)W * H * 4);
            if (prev)
                memcpy(prev, cv, (size_t)W * H * 4);
        }
        static const int IP[4] = {0, 4, 2, 1}, IS[4] = {8, 8, 4, 2};
        int row = 0, pass = 0;
        for (int r = 0; r < fh; r++) {
            int yy = r;
            if (lf & 0x40) {
                while (pass < 4 && IP[pass] + row * IS[pass] >= fh) {
                    pass++;
                    row = 0;
                }
                if (pass >= 4)
                    break;
                yy = IP[pass] + row * IS[pass];
                row++;
            }
            int y = fy + yy;
            if (y < 0 || y >= H)
                continue;
            for (int c = 0; c < fw; c++) {
                int x = fx + c, k = idx[r * fw + c];
                if (x < 0 || x >= W || k == tr)
                    continue;
                cv[y * W + x] = ((uint32_t)pal[k * 3] << 16) | ((uint32_t)pal[k * 3 + 1] << 8) | pal[k * 3 + 2];
            }
        }
        budget -= (long long)W * H * 4;
        if (budget < 0)
            break;
        fr[nf] = kmalloc((size_t)W * H * 4);
        if (!fr[nf])
            break;
        memcpy(fr[nf], cv, (size_t)W * H * 4);
        dl[nf] = (uint16_t)(delay < 2 ? 10 : delay);
        nf++;
        if (disp == 2)
            for (int y = fy; y < fy + fh && y < H; y++)
                for (int x = fx; x < fx + fw && x < W; x++)
                    if (x >= 0 && y >= 0)
                        cv[y * W + x] = 0;
        if (disp == 3 && prev)
            memcpy(cv, prev, (size_t)W * H * 4);
        disp = 0;
        tr = -1;
        delay = 10;
    }
    *ow = W;
    *oh = H;
out:
    if (cv)
        kfree(cv);
    if (prev)
        kfree(prev);
    if (pre)
        kfree(pre);
    if (suf)
        kfree(suf);
    if (stk)
        kfree(stk);
    if (idx)
        kfree(idx);
    return cv ? nf : 0;
}
