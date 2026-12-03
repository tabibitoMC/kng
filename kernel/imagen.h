#pragma once
#include <stdint.h>

uint32_t *img_decode(const uint8_t *d, int n, int *w, int *h, uint32_t fondo);

uint8_t *img_png_encode(const uint32_t *px, int w, int h, int stride, int *len);
