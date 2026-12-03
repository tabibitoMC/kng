#ifndef KBD_H
#define KBD_H
#include "viru.h"
enum { KBD_US = 0,
       KBD_LATAM = 1,
       KBD_ES = 2 };
void kbd_set_layout(int l);
int kbd_layout(void);
const char *kbd_layout_name(int l);
int kbd_feed(uint8_t byte);
#endif
