/**
 * @file types.h
 * @brief Shared data structures for the ESP32 Firewall Gateway
 *
 * Contains all struct/enum definitions used across tasks for
 * packet events, firewall decisions, rules, statistics, and source tracking.
 */

#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "app_config.h"

/* =============================================================================
 * Enumerations
 * ============================================================================= */

/** Network protocol type */
typedef enum {
    PROTO_UDP = 0,
    PROTO_TCP = 1
} protocol_t;

/** Firewall decision action */
typedef enum {
    ACTION_ALLOW      = 0,
    ACTION_BLOCK      = 1,
    ACTION_ALERT      = 2,
    ACTION_TEMP_BLOCK = 3
} firewall_action_t;

/* =============================================================================
 * Packet Event (Receiver -> Firewall)
 * ============================================================================= */

/**
 * @brief Packet metadata and payload extracted by the Packet Receiver Task.
 *
 * Pushed into the packet_queue for the Firewall Task to process.
 */
typedef struct {
    uint32_t    src_ip;                         /**< Source IP (network byte order) */
    uint16_t    src_port;                       /**< Source port (host byte order) */
    uint16_t    dst_port;                       /**< Destination/listening port (host byte order) */
    uint16_t    payload_len;                    /**< Actual payload length received */
    protocol_t  protocol;                       /**< UDP or TCP */
    uint32_t    timestamp_ms;                   /**< Timestamp in ms since boot */
    char        payload[MAX_PAYLOAD_COPY];      /**< Payload copy (truncated if larger) */
} packet_event_t;

/* =============================================================================
 * Firewall Decision (Firewall -> Logger, Firewall -> Forwarder)
 * ============================================================================= */

/** Maximum length for a firewall decision reason string */
#define MAX_REASON_LEN  64

/**
 * @brief Firewall decision for a packet.
 *
 * Created by the Firewall Task after applying rules.
 * Pushed to log_queue (always) and forward_queue (if allowed).
 */
typedef struct {
    firewall_action_t   action;                 /**< ALLOW, BLOCK, ALERT, TEMP_BLOCK */
    char                reason[MAX_REASON_LEN]; /**< Human-readable reason string */
    uint32_t            src_ip;                 /**< Source IP from original packet */
    uint16_t            src_port;               /**< Source port from original packet */
    uint16_t            dst_port;               /**< Destination port from original packet */
    uint16_t            payload_len;            /**< Payload length from original packet */
    protocol_t          protocol;               /**< Protocol from original packet */
    uint32_t            timestamp_ms;           /**< Timestamp from original packet */
    bool                forwarded;              /**< Whether packet was/will be forwarded */
    char                payload[MAX_PAYLOAD_COPY]; /**< Payload copy for forwarding */
} firewall_decision_t;

/* =============================================================================
 * Firewall Rules
 * ============================================================================= */

/**
 * @brief Active firewall rule set.
 *
 * Can be modified at runtime via the Rule Manager Task.
 * Protected by a mutex when accessed from multiple tasks.
 */
typedef struct {
    uint16_t    blocked_ports[32];              /**< Array of blocked port numbers */
    uint8_t     blocked_ports_count;            /**< Number of entries in blocked_ports */
    uint16_t    max_packet_size;                /**< Max allowed payload size in bytes */
    uint16_t    rate_limit_count;               /**< Max packets per source in window */
    uint32_t    rate_limit_window_ms;           /**< Rate limit time window in ms */
    uint8_t     port_scan_unique_ports;         /**< Unique port threshold for scan detection */
    uint32_t    port_scan_window_ms;            /**< Port scan detection window in ms */
    bool        firewall_enabled;               /**< Master enable/disable switch */
} firewall_rules_t;

/* =============================================================================
 * Firewall Statistics
 * ============================================================================= */

/**
 * @brief Aggregate statistics for display and logging.
 *
 * Protected by stats_mutex when accessed from multiple tasks.
 */
typedef struct {
    uint32_t    total_packets;                  /**< Total packets received */
    uint32_t    allowed_packets;                /**< Packets allowed through */
    uint32_t    blocked_packets;                /**< Packets blocked */
    uint32_t    oversized_blocks;               /**< Blocked due to oversized payload */
    uint32_t    forbidden_port_blocks;          /**< Blocked due to forbidden port */
    uint32_t    rate_limit_alerts;              /**< Rate limit alerts raised */
    uint32_t    port_scan_alerts;               /**< Port scan alerts raised */
    uint32_t    forwarding_successes;           /**< Successfully forwarded packets */
    uint32_t    forwarding_errors;              /**< Forwarding failures */
} firewall_stats_t;

/* =============================================================================
 * Source Tracker (per-source IP statistics for rate/scan detection)
 * ============================================================================= */

/**
 * @brief Per-source IP tracking entry.
 *
 * Used by the Firewall Task to track packet rates and unique ports
 * contacted by each source IP within a time window.
 */
typedef struct {
    uint32_t    src_ip;                                         /**< Source IP address */
    bool        active;                                         /**< Whether this slot is in use */
    uint32_t    packet_count;                                   /**< Packets received in current window */
    uint32_t    window_start_ms;                                /**< Start of current tracking window */
    uint16_t    unique_ports[MAX_TRACKED_PORTS_PER_SOURCE];     /**< Unique dest ports seen */
    uint8_t     unique_port_count;                              /**< Number of unique ports tracked */
    bool        is_temp_blocked;                                /**< Currently temporarily blocked */
    uint32_t    block_until_ms;                                 /**< Temp block expiry timestamp */
} source_tracker_t;

/* =============================================================================
 * Helper Macros
 * ============================================================================= */

/** Convert IPv4 uint32_t (network byte order) to printable octets */
#define IP2STR_NBO(ip)  \
    (unsigned int)((ip) & 0xFF),      \
    (unsigned int)(((ip) >> 8) & 0xFF),  \
    (unsigned int)(((ip) >> 16) & 0xFF), \
    (unsigned int)(((ip) >> 24) & 0xFF)

#define IPSTR_NBO   "%u.%u.%u.%u"

/** Get current time in milliseconds since boot */
#define GET_TIMESTAMP_MS()  ((uint32_t)(esp_timer_get_time() / 1000ULL))

#endif /* TYPES_H */
