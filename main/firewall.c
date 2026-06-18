/**
 * @file firewall.c
 * @brief Firewall / Analyzer Task implementation
 *
 * Receives packet events from the packet_queue, applies firewall rules:
 *   1. Forbidden port blocking (21, 23, 25)
 *   2. Oversized packet blocking (>MAX_PACKET_SIZE)
 *   3. Rate-limit detection per source IP
 *   4. Port-scan-like behavior detection
 *   5. Temporary blocking of offending sources
 *
 * Creates firewall decisions and pushes them to forward_queue (allowed)
 * and log_queue (all decisions).
 */

#include <string.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "app_config.h"
#include "types.h"
#include "firewall.h"

static const char *TAG = TAG_FIREWALL;

/* =============================================================================
 * Source Tracking Table
 * ============================================================================= */

static source_tracker_t source_table[MAX_TRACKED_SOURCES];

/**
 * @brief Find an existing tracker entry for the given source IP,
 *        or allocate a new one if space is available.
 *
 * @param src_ip  Source IP address (network byte order)
 * @param now_ms  Current timestamp in milliseconds
 * @return Pointer to tracker entry, or NULL if table is full
 */
static source_tracker_t *find_or_create_source(uint32_t src_ip, uint32_t now_ms)
{
    source_tracker_t *empty_slot = NULL;

    for (int i = 0; i < MAX_TRACKED_SOURCES; i++) {
        if (source_table[i].active && source_table[i].src_ip == src_ip) {
            return &source_table[i];
        }
        if (!source_table[i].active && empty_slot == NULL) {
            empty_slot = &source_table[i];
        }
    }

    /* Allocate new entry */
    if (empty_slot != NULL) {
        memset(empty_slot, 0, sizeof(source_tracker_t));
        empty_slot->src_ip          = src_ip;
        empty_slot->active          = true;
        empty_slot->packet_count    = 0;
        empty_slot->window_start_ms = now_ms;
        empty_slot->unique_port_count = 0;
        empty_slot->is_temp_blocked = false;
        empty_slot->block_until_ms  = 0;
        return empty_slot;
    }

    ESP_LOGW(TAG, "Source tracking table full (%d entries)", MAX_TRACKED_SOURCES);
    return NULL;
}

/**
 * @brief Reset a source tracker's window counters if the time window
 *        has expired.
 *
 * @param tracker   Pointer to source tracker entry
 * @param now_ms    Current timestamp in milliseconds
 * @param window_ms Window duration in milliseconds
 */
static void reset_window_if_expired(source_tracker_t *tracker,
                                    uint32_t now_ms, uint32_t window_ms)
{
    if ((now_ms - tracker->window_start_ms) >= window_ms) {
        tracker->packet_count       = 0;
        tracker->unique_port_count  = 0;
        tracker->window_start_ms    = now_ms;
    }
}

/**
 * @brief Add a destination port to the source's unique port list
 *        (for port-scan detection).
 *
 * @param tracker   Pointer to source tracker entry
 * @param dst_port  Destination port to record
 */
static void add_unique_port(source_tracker_t *tracker, uint16_t dst_port)
{
    /* Check if port is already tracked */
    for (int i = 0; i < tracker->unique_port_count; i++) {
        if (tracker->unique_ports[i] == dst_port) {
            return;  /* Already known */
        }
    }

    /* Add if space available */
    if (tracker->unique_port_count < MAX_TRACKED_PORTS_PER_SOURCE) {
        tracker->unique_ports[tracker->unique_port_count] = dst_port;
        tracker->unique_port_count++;
    }
}

/**
 * @brief Get a human-readable name for a blocked port.
 *
 * @param port  Port number
 * @return Service name string
 */
static const char *get_port_name(uint16_t port)
{
    switch (port) {
        case 21: return "ftp";
        case 23: return "telnet";
        case 25: return "smtp";
        default: return "custom";
    }
}

/* =============================================================================
 * Public API: Initialization
 * ============================================================================= */

void firewall_rules_init_defaults(firewall_rules_t *rules)
{
    memset(rules, 0, sizeof(firewall_rules_t));

    /* Blocked ports */
    uint16_t blocked[] = BLOCKED_PORTS_LIST;
    rules->blocked_ports_count = BLOCKED_PORTS_COUNT;
    for (int i = 0; i < BLOCKED_PORTS_COUNT && i < 32; i++) {
        rules->blocked_ports[i] = blocked[i];
    }

    /* Thresholds */
    rules->max_packet_size       = DEFAULT_MAX_PACKET_SIZE;
    rules->rate_limit_count      = DEFAULT_RATE_LIMIT_COUNT;
    rules->rate_limit_window_ms  = DEFAULT_RATE_LIMIT_WINDOW_MS;
    rules->port_scan_unique_ports = DEFAULT_PORT_SCAN_UNIQUE_PORTS;
    rules->port_scan_window_ms   = DEFAULT_PORT_SCAN_WINDOW_MS;
    rules->firewall_enabled      = DEFAULT_FIREWALL_ENABLED;
}

void firewall_stats_reset(firewall_stats_t *stats)
{
    memset(stats, 0, sizeof(firewall_stats_t));
}

/* =============================================================================
 * Firewall Task
 * ============================================================================= */

void firewall_task(void *pvParameters)
{
    firewall_task_params_t *params = (firewall_task_params_t *)pvParameters;

    QueueHandle_t     packet_queue   = params->packet_queue;
    QueueHandle_t     forward_queue  = params->forward_queue;
    QueueHandle_t     log_queue      = params->log_queue;
    SemaphoreHandle_t mutex          = params->stats_mutex;
    firewall_stats_t *stats          = params->stats;
    firewall_rules_t *rules         = params->rules;

    /* Initialize source tracking table */
    memset(source_table, 0, sizeof(source_table));

    ESP_LOGI(TAG, "Firewall Analyzer Task started. Waiting for packets...");

    packet_event_t packet;

    while (1) {
        /* Block until a packet event arrives */
        if (xQueueReceive(packet_queue, &packet, portMAX_DELAY) != pdPASS) {
            continue;
        }

        uint32_t now_ms = GET_TIMESTAMP_MS();

        /* Prepare the decision struct */
        firewall_decision_t decision = {0};
        decision.src_ip       = packet.src_ip;
        decision.src_port     = packet.src_port;
        decision.dst_port     = packet.dst_port;
        decision.payload_len  = packet.payload_len;
        decision.protocol     = packet.protocol;
        decision.timestamp_ms = packet.timestamp_ms;
        decision.forwarded    = false;

        /* Copy payload for potential forwarding */
        memcpy(decision.payload, packet.payload,
               (packet.payload_len < MAX_PAYLOAD_COPY) ? packet.payload_len : MAX_PAYLOAD_COPY);

        /* Lock stats mutex */
        xSemaphoreTake(mutex, portMAX_DELAY);

        stats->total_packets++;

        /* ================================================================
         * Rule 0: Check if firewall is enabled
         * ================================================================ */
        if (!rules->firewall_enabled) {
            decision.action = ACTION_ALLOW;
            snprintf(decision.reason, MAX_REASON_LEN, "ALLOW_FIREWALL_DISABLED");
            stats->allowed_packets++;
            decision.forwarded = true;
            goto apply_decision;
        }

        /* ================================================================
         * Rule 1: Forbidden port blocking
         * ================================================================ */
        for (int i = 0; i < rules->blocked_ports_count; i++) {
            if (packet.dst_port == rules->blocked_ports[i]) {
                decision.action = ACTION_BLOCK;
                snprintf(decision.reason, MAX_REASON_LEN,
                         "forbidden_port_%s", get_port_name(packet.dst_port));
                stats->blocked_packets++;
                stats->forbidden_port_blocks++;
                goto apply_decision;
            }
        }

        /* ================================================================
         * Rule 2: Oversized packet blocking
         * ================================================================ */
        if (packet.payload_len > rules->max_packet_size) {
            decision.action = ACTION_BLOCK;
            snprintf(decision.reason, MAX_REASON_LEN, "oversized_packet");
            stats->blocked_packets++;
            stats->oversized_blocks++;
            goto apply_decision;
        }

        /* ================================================================
         * Source tracking (for rules 3, 4, 5)
         * ================================================================ */
        {
            source_tracker_t *tracker = find_or_create_source(packet.src_ip, now_ms);

            if (tracker != NULL) {
                /* Reset window counters if the time window has expired */
                reset_window_if_expired(tracker, now_ms, rules->rate_limit_window_ms);

                /* Update counters */
                tracker->packet_count++;
                add_unique_port(tracker, packet.dst_port);

                /* ============================================================
                 * Rule 5: Check temporary block
                 * ============================================================ */
                if (tracker->is_temp_blocked) {
                    if (now_ms < tracker->block_until_ms) {
                        decision.action = ACTION_BLOCK;
                        snprintf(decision.reason, MAX_REASON_LEN, "source_temp_blocked");
                        stats->blocked_packets++;
                        goto apply_decision;
                    } else {
                        /* Temp block expired */
                        tracker->is_temp_blocked = false;
                        tracker->block_until_ms  = 0;
                        {
                            char ip_str[16];
                            snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(packet.src_ip));
                            ESP_LOGI(TAG, "Temp block expired for %s", ip_str);
                        }
                    }
                }

                /* ============================================================
                 * Rule 3: Rate-limit detection
                 * ============================================================ */
                if (tracker->packet_count > rules->rate_limit_count) {
                    decision.action = ACTION_ALERT;
                    snprintf(decision.reason, MAX_REASON_LEN,
                             "rate_limit_exceeded count=%u window_ms=%u",
                             (unsigned)tracker->packet_count,
                             (unsigned)rules->rate_limit_window_ms);
                    stats->rate_limit_alerts++;
                    stats->blocked_packets++;

                    /* Apply temporary block */
                    tracker->is_temp_blocked = true;
                    tracker->block_until_ms  = now_ms + TEMP_BLOCK_DURATION_MS;

                    {
                        char ip_str[16];
                        snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(packet.src_ip));
                        ESP_LOGW(TAG, "[ALERT] Rate limit: src=%s count=%u",
                                 ip_str, (unsigned)tracker->packet_count);
                    }
                    goto apply_decision;
                }

                /* ============================================================
                 * Rule 4: Port-scan-like behavior detection
                 * ============================================================ */
                if (tracker->unique_port_count > rules->port_scan_unique_ports) {
                    decision.action = ACTION_ALERT;
                    snprintf(decision.reason, MAX_REASON_LEN,
                             "port_scan_like_behavior unique_ports=%u window_ms=%u",
                             (unsigned)tracker->unique_port_count,
                             (unsigned)rules->port_scan_window_ms);
                    stats->port_scan_alerts++;
                    stats->blocked_packets++;

                    {
                        char ip_str[16];
                        snprintf(ip_str, sizeof(ip_str), IPSTR_NBO, IP2STR_NBO(packet.src_ip));
                        ESP_LOGW(TAG, "[ALERT] Port scan: src=%s unique_ports=%u",
                                 ip_str, (unsigned)tracker->unique_port_count);
                    }
                    goto apply_decision;
                }
            }
        }

        /* ================================================================
         * Rule 6: Normal traffic — ALLOW
         * ================================================================ */
        decision.action = ACTION_ALLOW;
        snprintf(decision.reason, MAX_REASON_LEN, "normal");
        stats->allowed_packets++;
        decision.forwarded = true;

apply_decision:
        /* Release stats mutex */
        xSemaphoreGive(mutex);

        /* Push allowed packets to forwarder queue */
        if (decision.action == ACTION_ALLOW && decision.forwarded) {
            if (xQueueSend(forward_queue, &decision, pdMS_TO_TICKS(100)) != pdPASS) {
                ESP_LOGW(TAG, "forward_queue full, could not forward packet");
                decision.forwarded = false;
            }
        }

        /* Push all decisions to log queue */
        if (xQueueSend(log_queue, &decision, pdMS_TO_TICKS(100)) != pdPASS) {
            ESP_LOGW(TAG, "log_queue full, dropping log entry");
        }
    }
}
