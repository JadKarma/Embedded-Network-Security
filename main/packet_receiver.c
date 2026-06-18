/**
 * @file packet_receiver.c
 * @brief Packet Receiver Task implementation
 *
 * Opens UDP sockets on multiple test ports and uses select() to listen
 * for incoming packets simultaneously. Extracts packet metadata and
 * pushes events into the packet_queue for the Firewall Task.
 *
 * Optionally opens a TCP listener on port 8080 for TCP traffic testing.
 */

#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "app_config.h"
#include "types.h"
#include "packet_receiver.h"
#include "wifi_manager.h"

static const char *TAG = TAG_RECEIVER;

/* =============================================================================
 * UDP Socket Management
 * ============================================================================= */

/** List of UDP ports to listen on */
static const uint16_t udp_listen_ports[] = LISTEN_PORTS_LIST;

/** UDP socket file descriptors (one per port) */
static int udp_sockets[LISTEN_PORTS_COUNT];

/**
 * @brief Create and bind a UDP socket on the given port.
 *
 * @param port  Port number to bind to
 * @return socket fd on success, -1 on failure
 */
static int create_udp_socket(uint16_t port)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Failed to create UDP socket for port %d: errno %d", port, errno);
        return -1;
    }

    /* Allow port reuse */
    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "Failed to bind UDP socket to port %d: errno %d", port, errno);
        close(sock);
        return -1;
    }

    ESP_LOGI(TAG, "UDP socket listening on port %d (fd=%d)", port, sock);
    return sock;
}

/* =============================================================================
 * TCP Socket Management (Optional)
 * ============================================================================= */

#if ENABLE_TCP_LISTENER

static int tcp_listen_sock = -1;

/**
 * @brief Create and bind a TCP listening socket.
 *
 * @param port  Port number to listen on
 * @return socket fd on success, -1 on failure
 */
static int create_tcp_listen_socket(uint16_t port)
{
    int sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Failed to create TCP socket for port %d: errno %d", port, errno);
        return -1;
    }

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {
        .sin_family      = AF_INET,
        .sin_port        = htons(port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        ESP_LOGE(TAG, "Failed to bind TCP socket to port %d: errno %d", port, errno);
        close(sock);
        return -1;
    }

    if (listen(sock, 4) < 0) {
        ESP_LOGE(TAG, "Failed to listen on TCP port %d: errno %d", port, errno);
        close(sock);
        return -1;
    }

    ESP_LOGI(TAG, "TCP socket listening on port %d (fd=%d)", port, sock);
    return sock;
}

/**
 * @brief Handle an accepted TCP connection.
 *
 * Reads one message, creates a packet_event_t, and pushes to queue.
 * Then closes the connection (simple one-shot per connection).
 */
static void handle_tcp_client(int client_sock, uint16_t listen_port,
                              QueueHandle_t packet_queue)
{
    struct sockaddr_in client_addr;
    socklen_t addr_len = sizeof(client_addr);
    getpeername(client_sock, (struct sockaddr *)&client_addr, &addr_len);

    char recv_buf[RECV_BUFFER_SIZE];
    int len = recv(client_sock, recv_buf, sizeof(recv_buf) - 1, 0);

    if (len > 0) {
        packet_event_t event = {0};
        event.src_ip       = client_addr.sin_addr.s_addr;
        event.src_port     = ntohs(client_addr.sin_port);
        event.dst_port     = listen_port;
        event.payload_len  = (uint16_t)len;
        event.protocol     = PROTO_TCP;
        event.timestamp_ms = GET_TIMESTAMP_MS();

        /* Copy payload (truncated if necessary) */
        int copy_len = (len < MAX_PAYLOAD_COPY) ? len : MAX_PAYLOAD_COPY - 1;
        memcpy(event.payload, recv_buf, copy_len);
        event.payload[copy_len] = '\0';

        {
            char ip_str[16];
            snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(event.src_ip));
            ESP_LOGI(TAG, "TCP packet: src=%s:%u dst_port=%u size=%d",
                     ip_str, event.src_port, event.dst_port, len);
        }

        if (xQueueSend(packet_queue, &event, pdMS_TO_TICKS(100)) != pdPASS) {
            ESP_LOGW(TAG, "packet_queue full, dropping TCP packet");
        }
    }

    close(client_sock);
}

#endif /* ENABLE_TCP_LISTENER */

/* =============================================================================
 * Packet Receiver Task
 * ============================================================================= */

void packet_receiver_task(void *pvParameters)
{
    packet_receiver_params_t *params = (packet_receiver_params_t *)pvParameters;
    QueueHandle_t packet_queue       = params->packet_queue;
    EventGroupHandle_t evt_group     = params->wifi_event_group;

    ESP_LOGI(TAG, "Packet Receiver Task started. Waiting for Wi-Fi AP...");

    /* Wait for AP to be ready before opening sockets */
    xEventGroupWaitBits(evt_group, WIFI_AP_STARTED_BIT,
                        pdFALSE, pdTRUE, portMAX_DELAY);

    ESP_LOGI(TAG, "Wi-Fi AP ready. Opening sockets...");

    /* Small delay to let the AP interface fully initialize */
    vTaskDelay(pdMS_TO_TICKS(1000));

    /* ---- Create UDP sockets ---- */
    int max_fd = -1;
    for (int i = 0; i < LISTEN_PORTS_COUNT; i++) {
        udp_sockets[i] = create_udp_socket(udp_listen_ports[i]);
        if (udp_sockets[i] < 0) {
            ESP_LOGE(TAG, "FATAL: Could not create socket for port %d", udp_listen_ports[i]);
            vTaskDelete(NULL);
            return;
        }
        if (udp_sockets[i] > max_fd) {
            max_fd = udp_sockets[i];
        }
    }

    /* ---- Create TCP listening socket (optional) ---- */
#if ENABLE_TCP_LISTENER
    tcp_listen_sock = create_tcp_listen_socket(TCP_LISTEN_PORT);
    if (tcp_listen_sock >= 0 && tcp_listen_sock > max_fd) {
        max_fd = tcp_listen_sock;
    }
#endif

    ESP_LOGI(TAG, "All sockets ready. Listening for packets...");

    /* ---- Main receive loop using select() ---- */
    char recv_buf[RECV_BUFFER_SIZE];

    while (1) {
        fd_set read_fds;
        FD_ZERO(&read_fds);

        /* Add all UDP sockets to the set */
        for (int i = 0; i < LISTEN_PORTS_COUNT; i++) {
            if (udp_sockets[i] >= 0) {
                FD_SET(udp_sockets[i], &read_fds);
            }
        }

#if ENABLE_TCP_LISTENER
        /* Add TCP listening socket */
        if (tcp_listen_sock >= 0) {
            FD_SET(tcp_listen_sock, &read_fds);
        }
#endif

        /* Wait for activity with a 1-second timeout (allows periodic checks) */
        struct timeval timeout = {
            .tv_sec  = 1,
            .tv_usec = 0,
        };

        int ready = select(max_fd + 1, &read_fds, NULL, NULL, &timeout);

        if (ready < 0) {
            ESP_LOGE(TAG, "select() error: errno %d", errno);
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }

        if (ready == 0) {
            /* Timeout — no data, just loop back */
            continue;
        }

        /* ---- Check each UDP socket ---- */
        for (int i = 0; i < LISTEN_PORTS_COUNT; i++) {
            if (udp_sockets[i] < 0 || !FD_ISSET(udp_sockets[i], &read_fds)) {
                continue;
            }

            struct sockaddr_in src_addr;
            socklen_t addr_len = sizeof(src_addr);

            int len = recvfrom(udp_sockets[i], recv_buf, sizeof(recv_buf) - 1, 0,
                               (struct sockaddr *)&src_addr, &addr_len);

            if (len < 0) {
                ESP_LOGE(TAG, "recvfrom() error on port %d: errno %d",
                         udp_listen_ports[i], errno);
                continue;
            }

            if (len == 0) {
                continue;
            }

            /* Build packet event */
            packet_event_t event = {0};
            event.src_ip       = src_addr.sin_addr.s_addr;
            event.src_port     = ntohs(src_addr.sin_port);
            event.dst_port     = udp_listen_ports[i];
            event.payload_len  = (uint16_t)len;
            event.protocol     = PROTO_UDP;
            event.timestamp_ms = GET_TIMESTAMP_MS();

            /* Copy payload safely (truncate if larger than buffer) */
            int copy_len = (len < MAX_PAYLOAD_COPY) ? len : MAX_PAYLOAD_COPY - 1;
            memcpy(event.payload, recv_buf, copy_len);
            event.payload[copy_len] = '\0';

            {
                char ip_str[16];
                snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(event.src_ip));
                ESP_LOGD(TAG, "UDP packet: src=%s:%u dst_port=%u size=%d",
                         ip_str, event.src_port, event.dst_port, len);
            }

            /* Push to packet queue for Firewall Task */
            if (xQueueSend(packet_queue, &event, pdMS_TO_TICKS(100)) != pdPASS) {
                ESP_LOGW(TAG, "packet_queue full, dropping packet from port %d",
                         udp_listen_ports[i]);
            }
        }

        /* ---- Check TCP listening socket ---- */
#if ENABLE_TCP_LISTENER
        if (tcp_listen_sock >= 0 && FD_ISSET(tcp_listen_sock, &read_fds)) {
            struct sockaddr_in client_addr;
            socklen_t addr_len = sizeof(client_addr);
            int client_sock = accept(tcp_listen_sock,
                                     (struct sockaddr *)&client_addr,
                                     &addr_len);
            if (client_sock >= 0) {
                {
                    char ip_str[16];
                    snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(client_addr.sin_addr.s_addr));
                    ESP_LOGI(TAG, "TCP connection from %s:%u",
                             ip_str, ntohs(client_addr.sin_port));
                }
                handle_tcp_client(client_sock, TCP_LISTEN_PORT, packet_queue);
            }
        }
#endif
    }
}
