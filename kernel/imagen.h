/* imagen.h — leer PNG y BMP, escribir PNG (capturas de pantalla). Pixeles 0x00RRGGBB. */
#pragma once
#include <stdint.h>
/* Decodifica PNG (8 bits: gris, RGB, paleta, con o sin alfa; sin entrelazado) o BMP (24/32 bits sin comprimir).
   Devuelve un buffer kmalloc de w*h pixeles (liberar con kfree) o 0. El alfa se mezcla sobre 'fondo'. */
uint32_t *img_decode(const uint8_t *d,int n,int *w,int *h,uint32_t fondo);
/* Codifica w*h pixeles como PNG (RGB, deflate sin compresion). Devuelve buffer kmalloc y su largo en *len, o 0. */
uint8_t *img_png_encode(const uint32_t *px,int w,int h,int stride,int *len);
