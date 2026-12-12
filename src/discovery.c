#include "discovery.h"
#include "network.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define NOVA_DISCOVERY_PORT 8788
#define NOVA_DISCOVERY_TIMEOUT_US 800000
#define NOVA_DISCOVERY_REQUEST "NOVA_DISCOVER_V1"
#define NOVA_DISCOVERY_REPLY "NOVA_NEXUS_V1|"

int nova_discover_backend(char *out, size_t out_size) {
    if (!out || out_size < 24) return -1;
    out[0] = 0;
    if (nova_net_init() < 0) return -2;

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -3;

    int enabled = 1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled));
    struct timeval timeout = {0, NOVA_DISCOVERY_TIMEOUT_US};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    struct sockaddr_in target;
    memset(&target, 0, sizeof(target));
    target.sin_len = sizeof(target);
    target.sin_family = AF_INET;
    target.sin_port = htons(NOVA_DISCOVERY_PORT);
    target.sin_addr.s_addr = htonl(INADDR_BROADCAST);

    const char request[] = NOVA_DISCOVERY_REQUEST;
    if (sendto(fd, request, sizeof(request) - 1, 0,
               (struct sockaddr *)&target, sizeof(target)) < 0) {
        close(fd);
        return -4;
    }

    char reply[96];
    struct sockaddr_in remote;
    socklen_t remote_len = sizeof(remote);
    int received = (int)recvfrom(fd, reply, sizeof(reply) - 1, 0,
                                 (struct sockaddr *)&remote, &remote_len);
    close(fd);
    if (received <= 0) return -5;
    reply[received] = 0;

    if (strncmp(reply, NOVA_DISCOVERY_REPLY, strlen(NOVA_DISCOVERY_REPLY)) != 0)
        return -6;
    char *end = NULL;
    long port = strtol(reply + strlen(NOVA_DISCOVERY_REPLY), &end, 10);
    if (!end || *end || port < 1 || port > 65535) return -7;

    char address[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, &remote.sin_addr, address, sizeof(address))) return -8;
    int written = snprintf(out, out_size, "http://%s:%ld/", address, port);
    if (written < 0 || (size_t)written >= out_size) return -9;

    mkdir("/data/nova", 0777);
    FILE *fp = fopen("/data/nova/backend.url.tmp", "w");
    if (!fp) return -10;
    if (fprintf(fp, "%s\\n", out) < 0) { fclose(fp); unlink("/data/nova/backend.url.tmp"); return -11; }
    if (fclose(fp) != 0) { unlink("/data/nova/backend.url.tmp"); return -12; }
    if (rename("/data/nova/backend.url.tmp", "/data/nova/backend.url") != 0) {
        unlink("/data/nova/backend.url.tmp");
        return -13;
    }
    return 0;
}
