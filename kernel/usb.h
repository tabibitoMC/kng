#ifndef USB_H
#define USB_H
#include "viru.h"

enum { USB_OTRO = 0,
       USB_TECLADO = 1,
       USB_RATON = 2,
       USB_MEMORIA = 3,
       USB_HUB = 4 };

int usb_init(void);
void usb_poll(void);
const char *usb_desc(void);
int usb_count(void);
const char *usb_name(int i);
int usb_kind(int i);
int usb_cmd(char *line);

int usb_disk_count(void);
int usb_disk_id(int k);
uint64_t usb_disk_sectors(int id);
int usb_disk_read(int id, uint32_t lba, uint32_t n, void *buf);
int usb_disk_write(int id, uint32_t lba, uint32_t n, const void *buf);
uint32_t usb_disk_gen(void);

extern void (*usb_key_hook)(uint8_t sc);
extern void (*usb_mouse_hook)(int dx, int dy, int b, int wheel);
#endif
