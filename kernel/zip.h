#ifndef ZIP_H
#define ZIP_H
#include "fs.h"

FsNode *zip_create(FsNode *src, FsNode *dir, const char *name);

int zip_extract(FsNode *zf, FsNode *dest);
int viru_inflate(const uint8_t *in, int n, uint8_t *out, int outmax);
#endif
