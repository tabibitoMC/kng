#ifndef DISK_H
#define DISK_H
#include "viru.h"
int disk_init(void);
uint32_t disk_sectors(void);
const char *disk_model(void);
const char *disk_kind(void);
int disk_read(uint32_t lba, void *buf, int n);
int disk_write(uint32_t lba, const void *buf, int n);

int virufs_mount(void);
int virufs_save(void);
int virufs_format(void);
int virufs_active(void);
void virufs_tick(void);
uint32_t virufs_last_size(void);
extern void *(*viru_mmio_map)(uint64_t phys, uint64_t len);
extern const uint8_t *(*viru_disk_image)(uint32_t *len);
int viru_install(void);
#endif
