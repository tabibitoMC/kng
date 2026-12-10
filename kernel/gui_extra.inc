static char ts_msg[96];
static uint32_t ts_t;
static FsNode *ts_file;
static const char *ts_cmd;
static void toast_geom(int *x, int *y, int *w, int *h) {
    int ax, ay, aw, ah;
    work_area(&ax, &ay, &aw, &ah);
    *w = k_max(260, text_w(ts_msg) + 70);
    *h = 50;
    *x = ax + aw - *w - 14;
    *y = ay + 12;
}
static void toast_mark(void) {
    int x, y, w, h;
    toast_geom(&x, &y, &w, &h);
    dmark(x - 10, y - 10, w + 40, h + 24);
}
static void toast(const char *m, FsNode *f) {
    if (ts_t)
        toast_mark();
    k_strcpy(ts_msg, m, sizeof ts_msg);
    ts_file = f;
    ts_cmd = 0;
    ts_t = kticks() | 1;
    toast_mark();
}
static void toast_cmd(const char *m, const char *cmd) {
    toast(m, 0);
    ts_cmd = cmd;
}
static void toast_tick(uint32_t t) {
    if (!ts_t)
        return;
    int e = (int)(t - ts_t);
    if (e > 330) {
        toast_mark();
        ts_t = 0;
        return;
    }
    static uint32_t nx;
    if ((e < 30 || e > 290) && (int)(t - nx) >= 0) {
        nx = t + 3;
        toast_mark();
    }
}
static void toast_draw(void) {
    if (!ts_t)
        return;
    int e = (int)(kticks() - ts_t), a = e < 25 ? e * 255 / 25 : e > 300 ? (330 - e) * 255 / 30
                                                                        : 255;
    if (a <= 0)
        return;
    int x, y, w, h;
    toast_geom(&x, &y, &w, &h);
    x += e < 25 ? (25 - e) * 24 / 25 : 0;
    rrect(x + 2, y + 5, w, h, 12, 0x000000, a * 50 / 255);
    if (ESTILO == 0) {
        rrect(x, y, w, h, 12, 0xffffff, a * 200 / 255);
        rrect_grad(x + 1, y + 1, w - 2, h - 2, 11, 0x6ab8ee, 0x1a5aa6, a * 235 / 255);
    } else
        rrect(x, y, w, h, 12, ESTILO == 1 ? 0x2b2b2b : 0x2a2a2c, a * 240 / 255);
    circle(x + 25, y + h / 2, 12, ACCENT, a);
    text_bold(x + 22, y + h / 2 - 8, "i", 0xffffff);
    if (a > 90) {
        text(x + 46, y + h / 2 - 8, ts_msg, 0xffffff);
    }
}
static int toast_click(void) {
    if (!ts_t)
        return 0;
    int x, y, w, h;
    toast_geom(&x, &y, &w, &h);
    if (!in_rect(mx, my, x, y, w, h))
        return 0;
    FsNode *f = ts_file;
    const char *c = ts_cmd;
    toast_mark();
    ts_t = 0;
    if (f)
        open_file(f);
    else if (c)
        run_in_terminal(c);
    return 1;
}

static void windows_open(FsNode *n) {
    FsNode *w = fs_resolve(fs_root(), "/usr/bin/wine");
    if (!w) {
        toast_cmd("Para abrir programas de Windows instala la capa de Windows (clic aqui)", "instalar wine");
        return;
    }
    char p[160];
    fs_path(n, p, sizeof p);
    char c[220] = "abrir windows \"";
    cat(c, sizeof c, p);
    cat(c, sizeof c, "\"");
    launch_set(n->name);
    run_quiet(c);
    if (!fs_resolve(fs_root(), "/root/.wine/drive_c"))
        toast("Preparando el disco C: de Windows (solo la primera vez)", 0);
}

static uint32_t fl_t;
static void flash_draw(void) {
    if (!fl_t)
        return;
    int e = (int)(kticks() - fl_t);
    if (e >= 18) {
        fl_t = 0;
        dirty = 1;
        return;
    }
    fill(0, 0, gw, gh, 0xffffff, (18 - e) * 200 / 18);
}
static void captura(void) {
    FsNode *d = fs_resolve(fs_root(), "/Imagenes");
    if (!d)
        d = fs_mkdir(fs_root(), "Imagenes");
    if (!d) {
        toast("No se pudo crear la carpeta Imagenes", 0);
        return;
    }
    render();
    int n = 0;
    uint8_t *png = img_png_encode(bb, gw, gh, gw, &n);
    if (!png) {
        toast("Falta memoria para la captura", 0);
        return;
    }
    char nm[40];
    for (int i = 1; i < 10000; i++) {
        nm[0] = 0;
        cat(nm, 40, "Captura ");
        cat_int(nm, 40, i);
        cat(nm, 40, ".png");
        if (!fs_find(d, nm))
            break;
    }
    FsNode *f = fs_create(d, nm, (const char *)png, n);
    kfree(png);
    if (!f) {
        toast("No hay espacio para la captura", 0);
        return;
    }
    fl_t = kticks() | 1;
    dirty = 1;
    char m[96] = "Captura guardada en Imagenes: ";
    cat(m, 96, nm);
    toast(m, f);
    if (snd_sys)
        hda_chime(1);
}

#define WALL_IMG 9
static uint32_t *wimg;
static int wiw, wih;
static void wall_from_img(void) {
    uint32_t sw = (uint32_t)gw * 65536u / (uint32_t)wiw, sh = (uint32_t)gh * 65536u / (uint32_t)wih, s = sw > sh ? sw : sh;
    uint32_t dw = (uint32_t)wiw * (s >> 8) >> 8, dh = (uint32_t)wih * (s >> 8) >> 8;
    if (dw < (uint32_t)gw)
        dw = (uint32_t)gw;
    if (dh < (uint32_t)gh)
        dh = (uint32_t)gh;
    uint32_t ix = ((uint32_t)wiw << 16) / dw, iy = ((uint32_t)wih << 16) / dh, ox = (dw - (uint32_t)gw) / 2, oy = (dh - (uint32_t)gh) / 2;
    for (int y = 0; y < gh; y++) {
        uint32_t fy = ((uint32_t)y + oy) * iy;
        int sy = (int)(fy >> 16), wy = (int)((fy >> 8) & 255);
        if (sy >= wih - 1) {
            sy = wih - 1;
            wy = 0;
        }
        const uint32_t *r0 = wimg + sy * wiw, *r1 = wimg + (sy + 1 < wih ? sy + 1 : sy) * wiw;
        for (int x = 0; x < gw; x++) {
            uint32_t fx = ((uint32_t)x + ox) * ix;
            int sx = (int)(fx >> 16), wx = (int)((fx >> 8) & 255);
            if (sx >= wiw - 1) {
                sx = wiw - 1;
                wx = 0;
            }
            int sx1 = sx + 1 < wiw ? sx + 1 : sx;
            uint32_t a = mix(r0[sx], r0[sx1], wx), c = mix(r1[sx], r1[sx1], wx);
            wall[y * gw + x] = mix(a, c, wy);
        }
    }
}
#define GIFMAX 160
static uint32_t *gfr[GIFMAX];
static uint16_t gdl[GIFMAX];
static int gn, gk;
static uint32_t gnext;
static void wimg_free(void) {
    if (gn) {
        for (int i = 0; i < gn; i++)
            kfree(gfr[i]);
        gn = gk = 0;
    } else if (wimg)
        kfree(wimg);
    wimg = 0;
}
static int fondo_cargar(FsNode *f) {
    if (!f || f->dir || !f->data)
        return -1;
    int w, h;
    const uint8_t *d = (const uint8_t *)f->data;
    if (f->size > 6 && d[0] == 'G' && d[1] == 'I' && d[2] == 'F') {
        static uint32_t *tf[GIFMAX];
        static uint16_t td[GIFMAX];
        int n = img_gif_frames(d, f->size, &w, &h, tf, td, GIFMAX);
        if (n <= 0)
            return -1;
        wimg_free();
        for (int i = 0; i < n; i++) {
            gfr[i] = tf[i];
            gdl[i] = td[i];
        }
        gn = n > 1 ? n : 0;
        gk = 0;
        gnext = 0;
        wimg = tf[0];
    } else {
        uint32_t *p = img_decode(d, f->size, &w, &h, 0x000000);
        if (!p)
            return -1;
        wimg_free();
        wimg = p;
    }
    wiw = w;
    wih = h;
    return 0;
}
static void fondo_imagen(FsNode *f) {
    if (fondo_cargar(f)) {
        toast("Esa imagen no se puede usar de fondo", 0);
        return;
    }
    char p[160];
    fs_path(f, p, sizeof p);
    cfg_set("fondo_img", p);
    cfg_set("fondo", "9");
    wall_i = WALL_IMG;
    foto_k = -1;
    build_wall();
    dirty = 1;
    toast(gn ? "Fondo animado puesto" : "Fondo de pantalla cambiado", 0);
}

static const char *FOTO_F[NFOTOS] = {"amanecer.jpg", "dia.jpg", "atardecer.jpg", "noche.jpg"};
static const char *FOTO_N[NFOTOS] = {"Amanecer", "Dia", "Atardecer", "Noche"};
static uint8_t foto_mal[NFOTOS];
static uint32_t *fthumb[NFOTOS];
static FsNode *foto_nodo(int k) {
    char p[64] = "/Imagenes/Fondos/";
    cat(p, sizeof p, FOTO_F[k]);
    return fs_resolve(fs_root(), p);
}
static int foto_ctx(void) {
    int h = clk_h < 0 ? 12 : clk_h;
    return h >= 5 && h < 10 ? 0 : h >= 10 && h < 17 ? 1 : h >= 17 && h < 20 ? 2 : 3;
}
static int foto_quiere(void) {
    if (wall_i == WALL_DYN)
        return foto_ctx();
    if (wall_i >= WALL_FOTO && wall_i < WALL_FOTO + NFOTOS)
        return wall_i - WALL_FOTO;
    return -1;
}
static int fondo_foto_prep(void) {
    int k = foto_quiere();
    if (k < 0)
        return wall_i == WALL_IMG && wimg;
    if (foto_k == k && wimg)
        return 1;
    if (foto_mal[k])
        return 0;
    FsNode *f = foto_nodo(k);
    if (!f)
        return 0;
    if (fondo_cargar(f)) {
        foto_mal[k] = 1;
        return 0;
    }
    foto_k = k;
    return 1;
}
static void fondo_tick(uint32_t t) {
    static uint32_t chk;
    int k = foto_quiere();
    if (k >= 0 && k != foto_k && t >= chk) {
        chk = t + 100;
        if (!foto_mal[k] && foto_nodo(k)) {
            build_wall();
            dirty = 1;
        }
    }
    if (gn > 1 && wall_i == WALL_IMG && !bloqueado && t >= gnext) {
        int top = win_top();
        if (top >= 0 && wins[top].maxed) {
            gnext = t + 20;
            return;
        }
        gk = (gk + 1) % gn;
        wimg = gfr[gk];
        gnext = t + (gdl[gk] < 7 ? 7 : gdl[gk]);
        wall_from_img();
        dirty = 1;
    }
}
static void fondo_cfg_set(int v) {
    char b[4] = {(char)(v == WALL_DYN ? '8' : 'A' + (v - WALL_FOTO)), 0};
    cfg_set("fondo", b);
}
static uint32_t *foto_thumb(int k) {
    if (fthumb[k] || foto_mal[k])
        return fthumb[k];
    FsNode *f = foto_nodo(k);
    if (!f || !f->data)
        return 0;
    int w, h;
    uint32_t *p = img_decode((const uint8_t *)f->data, f->size, &w, &h, 0);
    if (!p) {
        foto_mal[k] = 1;
        return 0;
    }
    fthumb[k] = kmalloc(THW * THH * 4);
    if (fthumb[k])
        for (int y = 0; y < THH; y++)
            for (int x = 0; x < THW; x++)
                fthumb[k][y * THW + x] = p[(y * h / THH) * w + x * w / THW];
    kfree(p);
    return fthumb[k];
}
static void fondos_fila(int x0, int y0) {
    for (int i = 0; i < 6; i++) {
        int tx = x0 + i * 96, ty = y0;
        int sel = i == 0 ? wall_i == WALL_DYN : i < 5 ? wall_i == WALL_FOTO + i - 1 : wall_i == WALL_IMG;
        if (sel)
            rrect(tx - 3, ty - 3, 86, 56, 7, 0xffffff, 255);
        rrect(tx, ty, 80, 50, 5, i == 5 ? TM->btn : 0x101820, 255);
        if (i < 5) {
            uint32_t *th = foto_thumb(i == 0 ? foto_ctx() : i - 1);
            if (th)
                for (int yy = 2; yy < 48; yy++)
                    for (int xx = 2; xx < 78; xx++)
                        px_blend(tx + xx, ty + yy, th[(yy * THH / 50) * THW + xx * THW / 80], 255);
            fill(tx + 2, ty + 32, 76, 16, 0x000000, 140);
            const char *nm = i == 0 ? "Dinamico" : FOTO_N[i - 1];
            text(tx + 40 - text_w(nm) / 2, ty + 32, nm, 0xffffff);
        } else {
            text_bold(tx + 40 - text_w("+") / 2, ty + 8, "+", 0xffffff);
            text(tx + 40 - text_w("Mi imagen") / 2, ty + 28, "Mi imagen", 0xffffff);
        }
    }
    text(x0, y0 + 58, "Dinamico cambia solo con la hora. Mi imagen: PNG, JPG o GIF animado.", C_DIM);
}
static int fondos_click(int lx, int ly) {
    for (int i = 0; i < 6; i++)
        if (in_rect(lx, ly, i * 96, 0, 80, 50)) {
            if (i == 5) {
                FsNode *d = fs_resolve(fs_root(), "/Imagenes");
                if (d)
                    fm_open_dir(d, 1);
                toast("Abre una imagen y pulsa Poner de fondo", 0);
                return 1;
            }
            int v = i == 0 ? WALL_DYN : WALL_FOTO + i - 1;
            int k = i == 0 ? foto_ctx() : i - 1;
            if (foto_mal[k] || !foto_nodo(k)) {
                toast("Ese fondo no esta en este sistema", 0);
                return 1;
            }
            wall_i = v;
            build_wall();
            fondo_cfg_set(v);
            dirty = 1;
            return 1;
        }
    return 0;
}

static int img_ext(const FsNode *n) {
    return ext_is(n, "png") || ext_is(n, "bmp") || ext_is(n, "jpg") || ext_is(n, "jpeg") || ext_is(n, "gif");
}
static int viewer_load(Win *w, FsNode *n) {
    if (w->img) {
        kfree(w->img);
        w->img = 0;
    }
    w->file = n;
    set_title(w, n->name);
    w->iw = w->ih = 0;
    if (n->data)
        w->img = img_decode((const uint8_t *)n->data, n->size, &w->iw, &w->ih, 0x2a2a2e);
    dwin(w);
    return w->img ? 0 : -1;
}
static void viewer_step(Win *w, int d) {
    if (!w->file || !w->file->parent)
        return;
    int n = fs_list(w->file->parent, fl, FLMAX), idx = -1;
    for (int i = 0; i < n; i++)
        if (fl[i] == w->file)
            idx = i;
    for (int k = 1; k <= n; k++) {
        int j = ((idx + d * k) % n + n) % n;
        if (!fl[j]->dir && img_ext(fl[j])) {
            viewer_load(w, fl[j]);
            return;
        }
    }
}
static void viewer_draw(Win *w, int cx, int cy, int cw, int ch) {
    fill(cx, cy, cw, ch, ESTILO == 0 ? 0xdce8f2 : 0x1c1c1f, 255);
    app_toolbar(cx, cy, cw, 44);
    button(cx + 10, cy + 8, 36, 28, "<", 0);
    button(cx + 50, cy + 8, 36, 28, ">", 0);
    button(cx + cw - 170, cy + 8, 160, 28, "Poner de fondo", 1);
    if (w->img) {
        char b[40] = "";
        cat_int(b, 40, w->iw);
        cat(b, 40, " x ");
        cat_int(b, 40, w->ih);
        text(cx + 100, cy + 14, b, C_DIM);
    }
    int ax = cx + 10, ay = cy + 54, aw = cw - 20, ah = ch - 64;
    if (aw < 10 || ah < 10)
        return;
    if (!w->img) {
        text(ax + aw / 2 - text_w("No se pudo abrir la imagen") / 2, ay + ah / 2 - 8, "No se pudo abrir la imagen", C_DIM);
        return;
    }
    int s = k_min(aw * 1024 / w->iw, ah * 1024 / w->ih);
    if (s > 2048)
        s = 2048;
    int dw = w->iw * s / 1024, dh = w->ih * s / 1024;
    if (dw < 1)
        dw = 1;
    if (dh < 1)
        dh = 1;
    int dx = ax + (aw - dw) / 2, dy = ay + (ah - dh) / 2;
    rrect(dx - 1, dy - 1, dw + 2, dh + 2, 2, 0x000000, 60);
    int X0, Y0, X1, Y1;
    clip_get(&X0, &Y0, &X1, &Y1);
    int x0 = k_max(dx, X0), y0 = k_max(dy, Y0), x1 = k_min(dx + dw, X1), y1 = k_min(dy + dh, Y1);
    for (int y = y0; y < y1; y++) {
        const uint32_t *r = w->img + (size_t)((y - dy) * w->ih / dh) * w->iw;
        uint32_t *o = bb + y * gw;
        for (int x = x0; x < x1; x++)
            o[x] = r[(x - dx) * w->iw / dw];
    }
}
static void viewer_click(Win *w, int lx, int ly, int cw) {
    if (in_rect(lx, ly, 10, 8, 36, 28))
        viewer_step(w, -1);
    else if (in_rect(lx, ly, 50, 8, 36, 28))
        viewer_step(w, 1);
    else if (in_rect(lx, ly, cw - 170, 8, 160, 28) && w->file)
        fondo_imagen(w->file);
}
static int viewer_open(FsNode *n) {
    int iw, ih;
    uint32_t *p = n->data ? img_decode((const uint8_t *)n->data, n->size, &iw, &ih, 0x2a2a2e) : 0;
    if (!p)
        return 0;
    kfree(p);
    open_new = 1;
    Win *w = open_app(A_IMAGE);
    open_new = 0;
    if (!w)
        return 0;
    viewer_load(w, n);
    return 1;
}

static int sw_open, sw_sel, sw_list[MAXW], sw_n;
static void sw_build(void) {
    sw_n = 0;
    for (int k = nord - 1; k >= 0; k--) {
        Win *w = &wins[order[k]];
        if (w->type == A_XWIN && w->xpop)
            continue;
        sw_list[sw_n++] = order[k];
    }
}
static void sw_geom(int *x, int *y, int *w, int *h) {
    int n = k_min(sw_n, 7);
    *w = n * 124 + 24;
    *h = 150;
    *x = (gw - *w) / 2;
    *y = (gh - *h) / 2;
}
static void sw_mark(void) {
    int x, y, w, h;
    sw_geom(&x, &y, &w, &h);
    dmark(x - 12, y - 12, w + 24, h + 28);
}
static void win_icon(const Win *w, int x, int y, int S) {
    if (w->type == A_XWIN) {
        xicon_draw(w, x, y, S, 255);
        return;
    }
    for (int i = 0; i < NDOCK; i++)
        if (DOCK_APP[i] == w->type) {
            icon_at(i, x, y, S, 255);
            return;
        }
    rrect(x, y, S, S, S / 4, ACCENT, 255);
    {
        char c[2] = {w->title[0], 0};
        text_bold(x + S / 2 - 4, y + S / 2 - 8, c, 0xffffff);
    }
}
static void sw_key(int c) {
    if (c == 0x500 || c == 0x505) {
        if (!sw_open) {
            sw_build();
            if (sw_n < 2)
                return;
            sw_open = 1;
            sw_sel = c == 0x500 ? 1 : sw_n - 1;
        } else {
            sw_mark();
            sw_sel = ((sw_sel + (c == 0x500 ? 1 : -1)) % sw_n + sw_n) % sw_n;
        }
        sw_mark();
        return;
    }
    if (c == 0x504 && sw_open) {
        sw_mark();
        sw_open = 0;
        int wi = sw_list[sw_sel];
        Win *w = &wins[wi];
        if (w->used) {
            if (w->minim) {
                w->minim = 0;
                w->aopen = 1;
                w->at0 = kticks();
            }
            focus(wi);
        }
        dirty = 1;
    }
}
static void sw_draw(void) {
    if (!sw_open)
        return;
    int x, y, w, h;
    sw_geom(&x, &y, &w, &h);
    for (int i = 3; i >= 1; i--)
        rrect(x - i, y - i + 4, w + 2 * i, h + 2 * i, 16 + i, 0x000000, 26);
    glass_panel(x, y, w, h, 16);
    int first = sw_sel >= 7 ? sw_sel - 6 : 0;
    for (int k = 0; k < 7 && first + k < sw_n; k++) {
        int i = first + k;
        Win *v = &wins[sw_list[i]];
        int tx = x + 12 + k * 124, ty = y + 12;
        if (i == sw_sel) {
            if (ESTILO == 0) {
                rrect(tx, ty, 118, 126, 10, 0xffffff, 170);
                rrect_grad(tx + 1, ty + 1, 116, 124, 9, 0xe0f4ff, 0x86c9f4, 240);
            } else
                rrect(tx, ty, 118, 126, 10, ACCENT, 200);
        }
        win_icon(v, tx + 35, ty + 16, 48);
        char t[18];
        int n = 0;
        for (const char *s = v->title; *s && n < 14; s++)
            t[n++] = *s;
        if (v->title[n]) {
            t[n++] = '.';
            t[n++] = '.';
        }
        t[n] = 0;
        uint32_t tc = ESTILO == 0 && i == sw_sel ? 0x0a2e55 : 0xffffff;
        text(tx + 59 - text_w(t) / 2, ty + 84, t, tc);
    }
}

static int sm_open, sm_hov = -1, sm_scroll;
static char sm_q[32];
static int sm_ql;
typedef struct {
    int kind, idx;
    const char *name;
} SmIt;
static SmIt sm_it[NDOCK + NPAPPS + NDAPPS];
static int sm_n;
static const char *SM_APP_NM[NDOCK] = {"Acerca de Virú OS", "Navegador", "Archivos", "Terminal", "Notas", "Calculadora", "Snake", "Ajustes", "Monitor", "Programas"};
static int sm_match(const char *nm) {
    if (!sm_ql)
        return 1;
    const char *t = trd(nm);
    return ci_find(nm, k_strlen(nm), sm_q) >= 0 || ci_find(t, k_strlen(t), sm_q) >= 0;
}
static void sm_build(void) {
    dapps_scan();
    sm_n = 0;
    for (int i = 0; i < NDOCK; i++)
        if (sm_match(SM_APP_NM[i])) {
            SmIt *s = &sm_it[sm_n++];
            s->kind = 0;
            s->idx = i;
            s->name = SM_APP_NM[i];
        }
    for (int i = 0; i < NPAPPS; i++)
        if (papp_installed(i) && sm_match(PAPPS[i].name)) {
            SmIt *s = &sm_it[sm_n++];
            s->kind = 1;
            s->idx = i;
            s->name = PAPPS[i].name;
        }
    for (int i = 0; i < ndapps; i++)
        if (sm_match(dapps[i].name)) {
            SmIt *s = &sm_it[sm_n++];
            s->kind = 2;
            s->idx = i;
            s->name = dapps[i].name;
        }
}
static void sm_geom(int *x, int *y, int *w, int *h) {
    int ax, ay, aw, ah;
    work_area(&ax, &ay, &aw, &ah);
    *w = k_min(620, aw - 20);
    *h = k_min(560, ah - 20);
    if (dock_pos < 2) {
        *x = ax + (aw - *w) / 2;
        *y = dock_pos == 0 ? ay + ah - *h - 8 : ay + 8;
    } else {
        *x = dock_pos == 2 ? ax + 8 : ax + aw - *w - 8;
        *y = ay + (ah - *h) / 2;
    }
}
static void sm_mark(void) {
    int x, y, w, h;
    sm_geom(&x, &y, &w, &h);
    dmark(x - 14, y - 14, w + 28, h + 32);
}
static void sm_toggle(void) {
    sm_open = !sm_open;
    sm_ql = 0;
    sm_q[0] = 0;
    sm_scroll = 0;
    sm_hov = -1;
    pw_open = 0;
    if (sm_open)
        sm_build();
    sm_mark();
    dirty = 1;
}
static void sm_item_icon(const SmIt *s, int x, int y, int S) {
    if (s->kind == 0) {
        icon_at(s->idx, x, y, S, 255);
        return;
    }
    uint32_t c = s->kind == 1 ? PAPPS[s->idx].col : mix(ACCENT, 0x808080, 80);
    rrect(x, y, S, S, S / 4, c, 255);
    rrect(x, y, S, S / 2, S / 4, 0xffffff, 40);
    char t[2] = {s->name[0], 0};
    if (S >= 30)
        text_scaled(x + S / 2 - S / 6, y + S / 2 - S / 4, t, 0xffffff, S / 2);
    else
        text_bold(x + S / 2 - 4, y + S / 2 - 8, t, 0xffffff);
}

static int sm_layout(int draw, int px, int py) {
    int x, y, w, h;
    sm_geom(&x, &y, &w, &h);
    if (!draw && !in_rect(px, py, x, y, w, h))
        return -1;
    uint32_t tc = 0xffffff, dc = ESTILO == 0 ? 0xdbe9f7 : 0xb8bcc8;
    int hit = 0;
    if (draw) {
        for (int i = 3; i >= 1; i--)
            rrect(x - i, y - i + 5, w + 2 * i, h + 2 * i, 18 + i, 0x000000, 26);
        glass_panel(x, y, w, h, 18);
    }

    if (draw) {
        rrect(x + 20, y + 18, w - 40, 38, 19, 0xffffff, ESTILO == 1 ? 30 : 90);
        rrect(x + 21, y + 19, w - 42, 36, 18, 0x10131f, ESTILO == 1 ? 170 : 110);
        circle(x + 42, y + 35, 7, tc, 255);
        circle(x + 42, y + 35, 5, 0x10131f, 255);
        line(x + 47, y + 40, x + 52, y + 45, 2, tc, 255);
        if (sm_ql) {
            int ex = text(x + 62, y + 29, sm_q, tc);
            if (((kticks() / 50) & 1) == 0)
                fill(ex + 1, y + 29, 2, 16, tc, 220);
        } else
            text(x + 62, y + 29, "Escribe para buscar programas", dc);
    }
    int by = y + h - 58;
    {
        static const char *BL[3] = {"Bloquear", "Reiniciar", "Apagar"};
        int bx = x + w - 20;
        for (int k = 2; k >= 0; k--) {
            if (k == 0 && !cu_user[0])
                continue;
            int bw = text_w(BL[k]) + 24;
            bx -= bw;
            if (draw)
                button(bx, by + 14, bw, 30, BL[k], k == 2 && sm_hov == 2002);
            else if (in_rect(px, py, bx, by + 14, bw, 30))
                return 2000 + k;
            bx -= 8;
        }
        if (draw) {
            fill(x + 16, by, w - 32, 1, 0xffffff, 50);
            circle(x + 40, by + 29, 15, ACCENT, 255);
            char in[2] = {cu_user[0] ? (char)(cu_user[0] >= 'a' && cu_user[0] <= 'z' ? cu_user[0] - 32 : cu_user[0]) : 'U', 0};
            text_bold(x + 36, by + 21, in, 0xffffff);
            text(x + 64, by + 21, cu_user[0] ? cu_user : "Usuario local", tc);
        } else if (in_rect(px, py, x + 20, by + 10, 180, 40))
            return 2003;
    }
    int top = y + 72, bottom = by - 6;
    if (!sm_ql) {
        if (draw)
            text_bold(x + 24, top, "Aplicaciones", tc);
        int cols = 5, tw = (w - 40) / cols;
        for (int i = 0; i < NDOCK; i++) {
            int tx = x + 20 + (i % cols) * tw, ty = top + 24 + (i / cols) * 90;
            if (draw) {
                if (sm_hov == 1000 + i)
                    rrect(tx + 4, ty, tw - 8, 84, 10, 0xffffff, ESTILO == 0 ? 90 : 30);
                icon_at(i, tx + tw / 2 - 22, ty + 6, 44, 255);
                const char *nm = i == 0 ? "Acerca de" : SM_APP_NM[i];
                text(tx + tw / 2 - text_w(nm) / 2, ty + 58, nm, tc);
            } else if (in_rect(px, py, tx + 4, ty, tw - 8, 84))
                return 1000 + i;
        }
        int ly = top + 24 + 180 + 10;
        if (draw) {
            text_bold(x + 24, ly, "Programas de Linux", tc);
        }
        int nl = sm_n - NDOCK, rows = (bottom - (ly + 24)) / 36;
        if (rows < 1)
            rows = 1;
        if (nl <= 0) {
            if (draw) {
                text(x + 24, ly + 28, "Todavia no hay programas de Linux.", dc);
                text(x + 24, ly + 48, "Instalalos desde Programas (por ejemplo Chrome o Brave).", dc);
            }
            return hit;
        }
        int c2 = 2, lw = (w - 48) / c2;
        if (sm_scroll * c2 >= nl)
            sm_scroll = 0;
        for (int r = 0; r < rows; r++)
            for (int c = 0; c < c2; c++) {
                int i = NDOCK + (sm_scroll + r) * c2 + c;
                if (i >= sm_n)
                    break;
                int lx = x + 24 + c * lw, yy = ly + 24 + r * 36;
                if (draw) {
                    if (sm_hov == 1000 + i)
                        rrect(lx, yy, lw - 8, 32, 8, 0xffffff, ESTILO == 0 ? 90 : 30);
                    sm_item_icon(&sm_it[i], lx + 6, yy + 4, 24);
                    text(lx + 38, yy + 8, sm_it[i].name, tc);
                } else if (in_rect(px, py, lx, yy, lw - 8, 32))
                    return 1000 + i;
            }
        if (draw && (nl + c2 - 1) / c2 > rows)
            text(x + w - 150, ly, "Flechas: mas", dc);
        return hit;
    }
    if (draw)
        text_bold(x + 24, top, sm_n ? "Resultados (Intro abre el primero)" : "Nada con ese nombre", tc);
    int rows = (bottom - (top + 24)) / 40;
    for (int r = 0; r < rows && r + sm_scroll < sm_n; r++) {
        int i = r + sm_scroll, yy = top + 24 + r * 40;
        if (draw) {
            if (sm_hov == 1000 + i || (r == 0 && sm_hov < 1000))
                rrect(x + 20, yy, w - 40, 36, 8, 0xffffff, ESTILO == 0 ? 90 : (r == 0 ? 40 : 30));
            sm_item_icon(&sm_it[i], x + 28, yy + 4, 28);
            text(x + 68, yy + 10, sm_it[i].name, tc);
            text(x + w - 150, yy + 10, sm_it[i].kind == 0 ? "Virú OS" : "Linux", dc);
        } else if (in_rect(px, py, x + 20, yy, w - 40, 36))
            return 1000 + i;
    }
    return hit;
}
static void sm_launch(int i) {
    if (i < 0 || i >= sm_n)
        return;
    SmIt *s = &sm_it[i];
    sm_toggle();
    if (s->kind == 0)
        open_app(DOCK_APP[s->idx]);
    else if (s->kind == 1) {
        char c[80] = "abrir ";
        cat(c, sizeof c, PAPPS[s->idx].cmd);
        launch_set(PAPPS[s->idx].name);
        run_quiet(c);
    } else {
        char c[260] = "abrir ";
        cat(c, sizeof c, dapps[s->idx].exec);
        launch_set(dapps[s->idx].name);
        run_quiet(c);
    }
    dirty = 1;
}
static void sm_draw(void) {
    if (sm_open)
        sm_layout(1, 0, 0);
}
static int sm_click(void) {
    int r = sm_layout(0, mx, my);
    if (r < 0) {
        sm_toggle();
        return dock_hit(mx, my) == 0;
    }
    if (r >= 2000) {
        int k = r - 2000;
        sm_toggle();
        if (k == 0)
            bloquear();
        else if (k == 1)
            apagar(1);
        else if (k == 2)
            apagar(0);
        else {
            open_app(A_SETTINGS);
            set_tab = 4;
        }
        return 1;
    }
    if (r >= 1000)
        sm_launch(r - 1000);
    return 1;
}
static void sm_hover(void) {
    int r = sm_layout(0, mx, my);
    if (r != sm_hov) {
        sm_hov = r;
        sm_mark();
    }
}
static void sm_key(int c) {
    if (c == 27) {
        sm_toggle();
        return;
    }
    if (c == '\n') {
        if (sm_ql && sm_n)
            sm_launch(sm_scroll);
        else if (sm_ql == 0) {
            sm_toggle();
        }
        return;
    }
    if (c == '\b') {
        if (sm_ql) {
            sm_ql -= u8_last(sm_q, sm_ql);
            sm_q[sm_ql] = 0;
            sm_scroll = 0;
            sm_build();
        }
        sm_mark();
        return;
    }
    if (c == KEY_DOWN) {
        sm_scroll++;
        if (sm_scroll > sm_n)
            sm_scroll = sm_n;
        sm_mark();
        return;
    }
    if (c == KEY_UP) {
        if (sm_scroll > 0)
            sm_scroll--;
        sm_mark();
        return;
    }
    if (c >= 0x400 || c < ' ')
        return;
    char e[2];
    int en = u8_enc(c, e);
    if (en && sm_ql + en < (int)sizeof sm_q - 1) {
        for (int i = 0; i < en; i++)
            sm_q[sm_ql++] = e[i];
        sm_q[sm_ql] = 0;
        sm_scroll = 0;
        sm_build();
    }
    sm_mark();
}

static int fs_under(FsNode *n, FsNode *top) {
    for (int g = 0; n && g < 64; g++, n = n->parent)
        if (n == top)
            return 1;
    return 0;
}
static void usb_before_unmount(FsNode *top) {
    for (int i = 0; i < MAXW; i++) {
        Win *w = &wins[i];
        if (fs_under(w->dir, top)) {
            w->dir = fs_root();
            w->scroll = 0;
        }
        if (fs_under(w->cwd, top))
            w->cwd = fs_root();
        if (fs_under(w->sel, top))
            w->sel = 0;
        if (fs_under(w->last, top))
            w->last = 0;
        if (fs_under(w->file, top))
            w->file = 0;
    }
    if (fs_under(ts_file, top))
        ts_file = 0;
    if (fs_under(fm_unz, top))
        fm_unz = 0;
    dirty = 1;
}
static void usb_tick(uint32_t t) {
    static uint32_t last;
    if ((int)(t - last) < 40)
        return;
    last = t;
    {
        char m[120];
        if (usb_storage_flush(m, sizeof m, 0) && m[0])
            toast(m, 0);
    }
    usb_unmount_hook = usb_before_unmount;
    char m[96];
    if (usb_storage_sync(m, sizeof m) && m[0]) {
        FsNode *u = fs_find(fs_root(), "USB");
        toast(m, u && u->child ? u : 0);
        if (u && !u->child)
            fs_remove(u);
        dirty = 1;
    }
}
