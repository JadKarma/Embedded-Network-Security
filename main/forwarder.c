/**
 * @file forwarder.c
 * @brief Forwarder Task implementation
 *
 * Receives allowed packet decisions from the forward_queue and sends
 * the payload to the configured upstream test server.
 *
 * Forwarding strategy:
 *   - UDP packets: forwarded via a persistent UDP socket (sendto)
 *   - TCP packets: forwarded by opening a short-lived TCP connection
 *     to the upstream server, sending the payload, then closing.
 *     This is a simple relay, not a full transparent TCP proxy.
 */

#include <string.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"

#include "app_config.h"
#include "types.h"
#include "forwarder.h"

static const char *TAG = TAG_FORWARDER;

/* =============================================================================
 * Helper: Build forwarding header
 * ============================================================================= */

/**
 * @brief Build a metadata header prepended to forwarded payloads.
 *
 * Format: [FWD src=x.x.x.x:port dst_port=N proto=UDP/TCP size=N]
 *
 * @param buf       Output buffer
 * @param buf_size  Size of output buffer
 * @param decision  The firewall decision containing packet metadata
 * @return Length of header string written
 */
static int build_fwd_header(char *buf, size_t buf_size,
                            const firewall_decision_t *decision)
{
    return snprintf(buf, buf_size,
        "[FWD src=" IPSTR_NBO ":%u dst_port=%u proto=%s size=%u] ",
        IP2STR_NBO(decision->src_ip),
        decision->src_port,
        decision->dst_port,
        (decision->protocol == PROTO_UDP) ? "UDP" : "TCP",
        decision->payload_len);
}

/**
 * @brief Assemble the complete forwarded message (header + payload).
 *
 * @param fwd_buf   Output buffer for the complete message
 * @param buf_size  Size of fwd_buf
 * @param decision  Firewall decision with payload
 * @return Total length of assembled message
 */
static int assemble_fwd_message(char *fwd_buf, size_t buf_size,
                                const firewall_decision_t *decision)
{
    char fwd_header[128];
    int header_len = build_fwd_header(fwd_header, sizeof(fwd_header), decision);
    int total_len = 0;

    if (header_len > 0 && header_len < (int)sizeof(fwd_header)) {
        memcpy(fwd_buf, fwd_header, header_len);
        total_len = header_len;
    }

    int send_len = decision->payload_len;
    if (send_len > MAX_PAYLOAD_COPY) {
        send_len = MAX_PAYLOAD_COPY;
    }

    if (send_len > 0 && (total_len + send_len) < (int)buf_size) {
        memcpy(fwd_buf + total_len, decision->payload, send_len);
        total_len += send_len;
    }

    return total_len;
}

/* =============================================================================
 * UDP Forwarding
 * ============================================================================= */

/**
 * @brief Forward a packet via UDP (using the persistent UDP socket).
 *
 * @param fwd_sock      Persistent UDP socket fd
 * @param upstream_addr Upstream server address struct
 * @param fwd_buf       Assembled message buffer
 * @param total_len     Total length of message
 * @param decision      Original decision (for logging)
 * @param mutex         Stats mutex
 * @param stats         Shared stats struct
 */
static void forward_udp(int fwd_sock, const struct sockaddr_in *upstream_addr,
                         const char *fwd_buf, int total_len,
                         const firewall_decision_t *decision,
                         SemaphoreHandle_t mutex, firewall_stats_t *stats)
{
    int sent = sendto(fwd_sock, fwd_buf, total_len, 0,
                      (const struct sockaddr *)upstream_addr,
                      sizeof(struct sockaddr_in));

    xSemaphoreTake(mutex, portMAX_DELAY);
    if (sent >= 0) {
        stats->forwarding_successes++;
        char ip_str[16];
        snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(decision->src_ip));
        ESP_LOGD(TAG, "UDP forwarded %d bytes to %s:%d (src=%s:%u)",
                 sent, UPSTREAM_SERVER_IP, UPSTREAM_SERVER_PORT,
                 ip_str, decision->src_port);
    } else {
        stats->forwarding_errors++;
        char ip_str[16];
        snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(decision->src_ip));
        ESP_LOGW(TAG, "UDP forward failed: errno %d (src=%s:%u)",
                 errno, ip_str, decision->src_port);
    }
    xSemaphoreGive(mutex);
}

/* =============================================================================
 * TCP Forwarding
 * ============================================================================= */

/**
 * @brief Forward a packet via TCP.
 *
 * Opens a short-lived TCP connection to the upstream server, sends the
 * payload (with metadata header), then closes the connection.
 *
 * This is a simple one-shot relay — not a full transparent TCP proxy.
 * Each forwarded TCP packet results in a new connection to upstream.
 *
 * @param fwd_buf   Assembled message buffer
 * @param total_len Total length of message
 * @param decision  Original decision (for logging)
 * @param mutex     Stats mutex
 * @param stats     Shared stats struct
 */
static void forward_tcp(const char *fwd_buf, int total_len,
                         const firewall_decision_t *decision,
                         SemaphoreHandle_t mutex, firewall_stats_t *stats)
{
    /* Create a TCP socket for this forwarding attempt */
    int tcp_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (tcp_sock < 0) {
        ESP_LOGW(TAG, "TCP forward: socket create failed: errno %d", errno);
        xSemaphoreTake(mutex, portMAX_DELAY);
        stats->forwarding_errors++;
        xSemaphoreGive(mutex);
        return;
    }

    /* Set a connect timeout via SO_SNDTIMEO (also affects connect on lwIP) */
    struct timeval timeout = { .tv_sec = 3, .tv_usec = 0 };
    setsockopt(tcp_sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    setsockopt(tcp_sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    /* Connect to upstream TCP server */
    struct sockaddr_in tcp_upstream = {
        .sin_family = AF_INET,
        .sin_port   = htons(UPSTREAM_SERVER_TCP_PORT),
    };
    inet_aton(UPSTREAM_SERVER_IP, &tcp_upstream.sin_addr);

    if (connect(tcp_sock, (struct sockaddr *)&tcp_upstream,
                sizeof(tcp_upstream)) < 0) {
        ESP_LOGW(TAG, "TCP forward: connect to %s:%d failed: errno %d",
                 UPSTREAM_SERVER_IP, UPSTREAM_SERVER_TCP_PORT, errno);
        close(tcp_sock);
        xSemaphoreTake(mutex, portMAX_DELAY);
        stats->forwarding_errors++;
        xSemaphoreGive(mutex);
        return;
    }

    /* Send the payload */
    int sent = send(tcp_sock, fwd_buf, total_len, 0);

    close(tcp_sock);

    xSemaphoreTake(mutex, portMAX_DELAY);
    if (sent >= 0) {
        stats->forwarding_successes++;
        char ip_str[16];
        snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(decision->src_ip));
        ESP_LOGD(TAG, "TCP forwarded %d bytes to %s:%d (src=%s:%u)",
                 sent, UPSTREAM_SERVER_IP, UPSTREAM_SERVER_TCP_PORT,
                 ip_str, decision->src_port);
    } else {
        stats->forwarding_errors++;
        char ip_str[16];
        snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(decision->src_ip));
        ESP_LOGW(TAG, "TCP forward send failed: errno %d (src=%s:%u)",
                 errno, ip_str, decision->src_port);
    }
    xSemaphoreGive(mutex);
}

/* =============================================================================
 * Forwarder Task
 * ============================================================================= */

void forwarder_task(void *pvParameters)
{
    forwarder_task_params_t *params = (forwarder_task_params_t *)pvParameters;

    QueueHandle_t     forward_queue = params->forward_queue;
    SemaphoreHandle_t mutex         = params->stats_mutex;
    firewall_stats_t *stats         = params->stats;

    ESP_LOGI(TAG, "Forwarder Task started.");
    ESP_LOGI(TAG, "Upstream UDP: %s:%d", UPSTREAM_SERVER_IP, UPSTREAM_SERVER_PORT);
    ESP_LOGI(TAG, "Upstream TCP: %s:%d", UPSTREAM_SERVER_IP, UPSTREAM_SERVER_TCP_PORT);

    /* Create persistent UDP socket for forwarding */
    int udp_fwd_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (udp_fwd_sock < 0) {
        ESP_LOGE(TAG, "Failed to create UDP forwarding socket: errno %d", errno);
        ESP_LOGE(TAG, "Forwarder Task cannot operate. Deleting task.");
        vTaskDelete(NULL);
        return;
    }

    /* Configure upstream UDP server address */
    struct sockaddr_in udp_upstream_addr = {
        .sin_family = AF_INET,
        .sin_port   = htons(UPSTREAM_SERVER_PORT),
    };

    if (inet_aton(UPSTREAM_SERVER_IP, &udp_upstream_addr.sin_addr) == 0) {
        ESP_LOGE(TAG, "Invalid upstream server IP: %s", UPSTREAM_SERVER_IP);
        close(udp_fwd_sock);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "Forwarding sockets ready. Waiting for allowed packets...");

    firewall_decision_t decision;
    char fwd_buf[MAX_PAYLOAD_COPY + 128];

    while (1) {
        /* Block until an allowed packet decision arrives */
        if (xQueueReceive(forward_queue, &decision, portMAX_DELAY) != pdPASS) {
            continue;
        }

        /* Only forward ALLOW decisions */
        if (decision.action != ACTION_ALLOW) {
            continue;
        }

        /* Assemble the forwarded message (header + payload) */
        int total_len = assemble_fwd_message(fwd_buf, sizeof(fwd_buf), &decision);

        /* Route to the appropriate forwarder based on protocol */
        if (decision.protocol == PROTO_TCP) {
            forward_tcp(fwd_buf, total_len, &decision, mutex, stats);
        } else {
            forward_udp(udp_fwd_sock, &udp_upstream_addr,
                        fwd_buf, total_len, &decision, mutex, stats);
        }
    }
}
