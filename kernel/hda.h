/* hda.h — sonido (Intel High Definition Audio). Salida fija: 48 kHz, 16 bits con signo (little endian), estereo. */
#pragma once
#include <stdint.h>
int  hda_init(void);                         /* 0 = hay tarjeta de sonido lista */
int  hda_ready(void);
int  hda_write(const uint8_t *pcm,int n);    /* copia lo que quepa (sin bloquear); devuelve bytes aceptados */
void hda_poll(void);                         /* llamar seguido: limpia lo ya sonado para que no se repita */
int  hda_cmd(char *l);                       /* comandos de la terminal: sonido, sonido prueba, sonido volumen N */
int  hda_volume(void);                       /* 0..100 */
void hda_set_volume(int v);
const char *hda_desc(void);
void hda_chime(int kind);                    /* 0 encender, 1 entrar, 2 apagar (sin bloquear) */
int  hda_chime_busy(void);
