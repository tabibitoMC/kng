#pragma once
#include <stdint.h>
int hda_init(void);
int hda_ready(void);
int hda_write(const uint8_t *pcm, int n);
void hda_poll(void);
int hda_cmd(char *l);
int hda_volume(void);
void hda_set_volume(int v);
const char *hda_desc(void);
void hda_chime(int kind);
int hda_chime_busy(void);
