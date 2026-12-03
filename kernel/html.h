#ifndef HTML_H
#define HTML_H
#include "viru.h"
#define HTML_MAXLINKS 400
typedef struct {
    int x, y, w, h, href;
} HLink;
typedef struct {
    HLink links[HTML_MAXLINKS];
    int nlinks;
    char hrefs[64][192];
    int nhrefs;
    char title[48];
    int content_h;
} HPage;

extern uint32_t html_col_txt, html_col_dim, html_col_h;
void html_render(const char *html, int len, int x, int y, int w, int h, int scroll, uint32_t link_col, int draw, HPage *out);
const char *html_builtin(const char *url, int *len);
#endif
