#pragma once
#include <stdint.h>

uint32_t *img_decode(const uint8_t *d, int n, int *w, int *h, uint32_t fondo);

int img_gif_frames(const uint8_t *d, int n, int *w, int *h, uint32_t **frames, uint16_t *delays, int maxf);

uint8_t *img_png_encode(const uint32_t *px, int w, int h, int stride, int *len);
