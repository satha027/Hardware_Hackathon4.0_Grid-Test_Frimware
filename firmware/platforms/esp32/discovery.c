/* UDP discovery with bounded receive and nonce echo, for read-only commissioning. */
#include "discovery.h"
#include "app_config.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include "esp_random.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"

bool discovery_find(char *ipv4, size_t capacity, uint16_t *port)
{
    if ((ipv4 == NULL) || (capacity < 16U) || (port == NULL)) { return false; }
    int socket_fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_fd < 0) { return false; }
    bool found = false;
    int enabled = 1;
    struct timeval timeout = {.tv_sec = 1, .tv_usec = 0};
    struct sockaddr_in destination = {.sin_family = AF_INET,
        .sin_port = htons(APP_DISCOVERY_PORT), .sin_addr.s_addr = INADDR_BROADCAST};
    uint32_t nonce = esp_random();
    char request[80];
    int length = snprintf(request, sizeof(request), "GRIDTEST_DISCOVER 1 %08" PRIx32, nonce);
    if ((length > 0) && ((size_t)length < sizeof(request)) &&
        (setsockopt(socket_fd, SOL_SOCKET, SO_BROADCAST, &enabled, sizeof(enabled)) == 0) &&
        (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0) &&
        (sendto(socket_fd, request, (size_t)length, 0, (struct sockaddr *)&destination, sizeof(destination)) == length))
    {
        char response[96];
        struct sockaddr_in source;
        socklen_t source_size = sizeof(source);
        int received = recvfrom(socket_fd, response, sizeof(response)-1U, 0,
                                (struct sockaddr *)&source, &source_size);
        if (received > 0)
        {
            response[received] = '\0';
            uint32_t echo = 0U;
            unsigned offered_port = 0U;
            int consumed = 0;
            if ((sscanf(response, "GRIDTEST_OFFER 1 %8" SCNx32 " %u%n", &echo, &offered_port, &consumed) == 2) &&
                (consumed == received) && (echo == nonce) && (offered_port > 0U) && (offered_port <= UINT16_MAX) &&
                (source.sin_family == AF_INET) && (inet_ntop(AF_INET, &source.sin_addr, ipv4, capacity) != NULL))
            { *port = (uint16_t)offered_port; found = true; }
        }
    }
    if (close(socket_fd) != 0) { ESP_LOGW("discovery", "Socket close failed"); }
    return found;
}
