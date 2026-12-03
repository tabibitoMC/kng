#ifndef NET_H
#define NET_H
#include "viru.h"
int net_init(void);
void net_poll(void);
uint32_t net_mmio_addr(void);
int net_state(void);
void net_info(char *out, int max);
int net_cmd(char *line);

int http_get(const char *url);
int http_poll(void);
char *http_take(int *len);
int http_is_html(void);
int http_status(void);
const char *http_error(void);
const char *http_final_url(void);
void http_cancel(void);

int net_ip_send(uint8_t proto, uint32_t dst, const uint8_t *pl, int plen);
int net_udp_send(uint32_t dst, uint16_t sp, uint16_t dp, const uint8_t *d, int n);
uint32_t net_my_ip(void);
uint32_t net_dns_addr(void);
uint32_t net_gw_addr(void);
extern void (*sock_tick_hook)(void);
extern int (*sock_ip_hook)(uint8_t proto, uint32_t src, uint32_t dst, const uint8_t *p, int n);
#endif
