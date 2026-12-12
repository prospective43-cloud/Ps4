#pragma once
#include <stddef.h>
int nova_net_init(void);
void nova_net_term(void);
int nova_net_get(const char *url, char *out, size_t out_size, int *http_status);
int nova_net_get_auth(const char *url, const char *bearer, char *out, size_t out_size, int *http_status);

int nova_net_post_json(const char *url, const char *bearer, const char *json_body, char *out, size_t out_size, int *http_status);
