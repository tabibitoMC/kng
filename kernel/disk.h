#ifndef DISK_H
#define DISK_H
#include "kng.h"
int disk_init(void);
uint32_t disk_sectors(void);
const char *disk_model(void);
const char *disk_kind(void);
int disk_read(uint32_t lba, void *buf, int n);
int disk_write(uint32_t lba, const void *buf, int n);

int kngfs_mount(void);
int kngfs_save(void);
int kngfs_format(void);
int kngfs_active(void);
void kngfs_tick(void);
uint32_t kngfs_last_size(void);
extern void *(*kng_mmio_map)(uint64_t phys, uint64_t len);
extern const uint8_t *(*kng_disk_image)(uint32_t *len);
int kng_install(void);
#endif
