#ifndef FAT_H
#define FAT_H
#include "viru.h"
#include "fs.h"
int fat_mount_usb(int id, FsNode *dir, uint64_t budget, char *label, int lmax, int *files, void **handle);
int usb_storage_flush(char *msg, int max, int force);

int usb_storage_sync(char *msg, int max);
extern void (*usb_unmount_hook)(FsNode *d);
#endif
