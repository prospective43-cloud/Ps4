#pragma once
#include <stddef.h>

/* Finds a NOVA phone backend on the current LAN and persists its base URL.
   Returns 0 on success; existing configuration is never deleted on failure. */
int nova_discover_backend(char *out, size_t out_size);
