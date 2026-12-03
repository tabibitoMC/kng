#ifndef GUI_H
#define GUI_H
#include "viru.h"
#define KEY_UP 0x11
#define KEY_DOWN 0x12
#define KEY_LEFT 0x13
#define KEY_RIGHT 0x14
#define KEY_PGUP 0x15
#define KEY_PGDN 0x16
int gui_init(uint32_t *fb, int w, int h, int pitch_bytes);
void gui_mouse_event(int dx, int dy, int buttons);
void gui_mouse_abs(int x, int y, int buttons);
void gui_key(int c);
void gui_frame(void);
void gui_rawkey(int byte);
void gui_open_xscreen(int w, int h);
int gui_screen_size(int *w, int *h);
void gui_force_redraw(void);
int gui_ready(void);
void gui_panic(const char *name, const char *ipname, uint64_t ip, uint64_t err, uint64_t cr2, int has_cr2);
void gui_storage_ready(void);
#endif
