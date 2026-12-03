#ifndef GFX_H
#define GFX_H
#include "viru.h"
extern int gw, gh;
extern uint32_t *bb;
int gfx_init(uint32_t *front, int w, int h, int pitch_bytes);
int gfx_scale(void);
void gfx_set_scale_pref(int p);
int gfx_phys_w(void);
int gfx_phys_h(void);
void gfx_set_bpp(int bpp);
int gfx_resize(uint32_t *front, int w, int h, int pitch_bytes);
void gfx_present(void);
void gfx_front_px(int x, int y, uint32_t c);
void gfx_present_rect(int x, int y, int w, int h);
void clip_base(int x, int y, int w, int h);
void clip_set(int x, int y, int w, int h);
void clip_reset(void);
uint32_t mix(uint32_t a, uint32_t b, int t);
void px_blend(int x, int y, uint32_t c, int a);
void fill(int x, int y, int w, int h, uint32_t c, int a);
void blit32(int x, int y, const uint32_t *src, int stride_px, int w, int h);
void rrect(int x, int y, int w, int h, int r, uint32_t c, int a);
void circle(int cx, int cy, int r, uint32_t c, int a);
void poly(const int *xy, int n, uint32_t c, int a);
void line(int x0, int y0, int x1, int y1, int t, uint32_t c, int a);
void ellipse_ring(int cx, int cy, int rx, int ry, uint32_t c);
int text(int x, int y, const char *s, uint32_t c);
int text_bold(int x, int y, const char *s, uint32_t c);
int text_big(int x, int y, const char *s, uint32_t c);
int text_w(const char *s);
void crown(int x, int y, int w, uint32_t body, uint32_t bar, int a);
void pilco(int x, int y, int w, int flap, int mono, uint32_t mc, int a);
void clip_get(int *x0, int *y0, int *x1, int *y1);
void blit_pm_scaled(int x, int y, int dw, int dh, const uint32_t *src, int sw, int sh, int alpha);
void rrect_grad(int x, int y, int w, int h, int r, uint32_t c0, uint32_t c1, int a);
int text_scaled(int x, int y, const char *s, uint32_t c, int h);
int text_scaled_w(const char *s, int h);
void blur_rect(int x, int y, int w, int h, int r);
void blit_pm_reflect(int x, int y, int dw, int dh, const uint32_t *src, int sw, int sh, int alpha);
#endif
