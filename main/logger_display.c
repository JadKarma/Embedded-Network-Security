/**
 * @file logger_display.c
 * @brief Logging / Display Task implementation
 *
 * Reads firewall decisions from the log_queue, prints formatted logs
 * to the serial monitor, and optionally updates the OLED display
 * with aggregate statistics.
 *
 * Serial output format examples:
 *   [ALLOW] src=192.168.4.2:53000 dst_port=5000 proto=UDP size=120 reason=normal forwarded=yes
 *   [BLOCK] src=192.168.4.2:53001 dst_port=23 proto=UDP size=80 reason=forbidden_port_telnet forwarded=no
 *   [ALERT] src=192.168.4.2 reason=rate_limit_exceeded count=25 window_ms=10000
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "app_config.h"
#include "types.h"
#include "logger_display.h"
#include "wifi_manager.h"
#include "oled_ssd1306.h"

static const char *TAG = TAG_LOGGER;

/* =============================================================================
 * Helper Functions
 * ============================================================================= */

/**
 * @brief Convert firewall action to its string tag.
 */
static const char *action_to_str(firewall_action_t action)
{
    switch (action) {
        case ACTION_ALLOW:      return "ALLOW";
        case ACTION_BLOCK:      return "BLOCK";
        case ACTION_ALERT:      return "ALERT";
        case ACTION_TEMP_BLOCK: return "TEMP_BLOCK";
        default:                return "UNKNOWN";
    }
}

/**
 * @brief Convert protocol enum to string.
 */
static const char *protocol_to_str(protocol_t proto)
{
    switch (proto) {
        case PROTO_UDP: return "UDP";
        case PROTO_TCP: return "TCP";
        default:        return "???";
    }
}

/**
 * @brief Print a firewall decision to the serial monitor.
 */
static void print_decision(const firewall_decision_t *d)
{
    /* Use printf directly for clean, structured output
     * (ESP_LOG adds timestamps and tags which we already handle) */
    printf("[%s] src=" IPSTR_NBO ":%u dst_port=%u proto=%s size=%u reason=%s forwarded=%s\n",
           action_to_str(d->action),
           IP2STR_NBO(d->src_ip),
           d->src_port,
           d->dst_port,
           protocol_to_str(d->protocol),
           d->payload_len,
           d->reason,
           d->forwarded ? "yes" : "no");
}

/**
 * @brief Print periodic statistics summary to serial.
 */
static void print_stats_summary(firewall_stats_t *stats, SemaphoreHandle_t mutex,
                                EventGroupHandle_t wifi_evt)
{
    xSemaphoreTake(mutex, portMAX_DELAY);
    uint32_t total    = stats->total_packets;
    uint32_t allowed  = stats->allowed_packets;
    uint32_t blocked  = stats->blocked_packets;
    uint32_t oversized = stats->oversized_blocks;
    uint32_t forbidden = stats->forbidden_port_blocks;
    uint32_t rate_lim = stats->rate_limit_alerts;
    uint32_t port_scan = stats->port_scan_alerts;
    uint32_t fwd_ok   = stats->forwarding_successes;
    uint32_t fwd_err  = stats->forwarding_errors;
    xSemaphoreGive(mutex);

    bool sta_connected = wifi_manager_is_sta_connected(wifi_evt);
    char sta_ip[16];
    wifi_manager_get_sta_ip_str(sta_ip, sizeof(sta_ip));

    printf("\n");
    printf("============== ESP32 FIREWALL STATUS ==============\n");
    printf("  AP IP:         192.168.4.1\n");
    printf("  STA Status:    %s\n", sta_connected ? "CONNECTED" : "DISCONNECTED");
    printf("  STA IP:        %s\n", sta_ip);
    printf("  ---\n");
    printf("  Total Packets: %lu\n", (unsigned long)total);
    printf("  Allowed:       %lu\n", (unsigned long)allowed);
    printf("  Blocked:       %lu\n", (unsigned long)blocked);
    printf("    Oversized:   %lu\n", (unsigned long)oversized);
    printf("    Forbidden:   %lu\n", (unsigned long)forbidden);
    printf("    Rate Limit:  %lu\n", (unsigned long)rate_lim);
    printf("    Port Scan:   %lu\n", (unsigned long)port_scan);
    printf("  Forwarded OK:  %lu\n", (unsigned long)fwd_ok);
    printf("  Forward Errs:  %lu\n", (unsigned long)fwd_err);
    printf("===================================================\n\n");
}

/* =============================================================================
 * OLED Display Update
 * ============================================================================= */

#if ENABLE_OLED
/**
 * @brief Update the OLED display with current statistics.
 */
static void update_oled(firewall_stats_t *stats, SemaphoreHandle_t mutex,
                        EventGroupHandle_t wifi_evt, const char *last_reason)
{
    if (!oled_is_available()) {
        return;
    }

    xSemaphoreTake(mutex, portMAX_DELAY);
    uint32_t total   = stats->total_packets;
    uint32_t allowed = stats->allowed_packets;
    uint32_t blocked = stats->blocked_packets;
    xSemaphoreGive(mutex);

    bool sta_connected = wifi_manager_is_sta_connected(wifi_evt);

    char line[22];  /* 128px / 6px per char = ~21 chars per line */

    oled_clear();

    /* Line 0: Title */
    oled_draw_string(0, 0, "ESP32 FIREWALL");

    /* Line 1: AP IP */
    oled_draw_string(0, 8, "AP: 192.168.4.1");

    /* Line 2: STA status */
    snprintf(line, sizeof(line), "STA: %s", sta_connected ? "Connected" : "Discon.");
    oled_draw_string(0, 16, line);

    /* Line 3: Total packets */
    snprintf(line, sizeof(line), "Total: %lu", (unsigned long)total);
    oled_draw_string(0, 24, line);

    /* Line 4: Allowed */
    snprintf(line, sizeof(line), "Allow: %lu", (unsigned long)allowed);
    oled_draw_string(0, 32, line);

    /* Line 5: Blocked */
    snprintf(line, sizeof(line), "Block: %lu", (unsigned long)blocked);
    oled_draw_string(0, 40, line);

    /* Line 6: Last reason (truncated to fit) */
    snprintf(line, sizeof(line), "Last: %.15s", last_reason);
    oled_draw_string(0, 48, line);

    oled_update();
}
#endif /* ENABLE_OLED */

/* =============================================================================
 * Logger / Display Task
 * ============================================================================= */

void logger_display_task(void *pvParameters)
{
    logger_task_params_t *params = (logger_task_params_t *)pvParameters;

    QueueHandle_t       log_queue  = params->log_queue;
    SemaphoreHandle_t   mutex      = params->stats_mutex;
    firewall_stats_t   *stats      = params->stats;
    EventGroupHandle_t  wifi_evt   = params->wifi_event_group;

    ESP_LOGI(TAG, "Logger/Display Task started.");

    /* Initialize OLED if enabled */
#if ENABLE_OLED
    esp_err_t oled_ret = oled_init();
    if (oled_ret == ESP_OK) {
        ESP_LOGI(TAG, "OLED display initialized successfully");
        oled_clear();
        oled_draw_string(0, 0, "ESP32 FIREWALL");
        oled_draw_string(0, 16, "Initializing...");
        oled_update();
    } else {
        ESP_LOGW(TAG, "OLED initialization failed (err=%d). Using serial only.", oled_ret);
    }
#else
    ESP_LOGI(TAG, "OLED display disabled. Using serial output only.");
#endif

    char last_reason[MAX_REASON_LEN] = "none";
    uint32_t decision_count = 0;
    uint32_t last_stats_print_ms = 0;

    firewall_decision_t decision;

    while (1) {
        /* Wait for a log entry with a timeout (allows periodic stats printing) */
        BaseType_t got = xQueueReceive(log_queue, &decision, pdMS_TO_TICKS(5000));

        if (got == pdPASS) {
            /* Print the decision to serial */
            print_decision(&decision);

            /* Save last reason for OLED display */
            strncpy(last_reason, decision.reason, MAX_REASON_LEN - 1);
            last_reason[MAX_REASON_LEN - 1] = '\0';

            decision_count++;

            /* Update OLED every 5 decisions or on alerts/blocks */
#if ENABLE_OLED
            if (decision_count % 5 == 0 ||
                decision.action == ACTION_ALERT ||
                decision.action == ACTION_BLOCK) {
                update_oled(stats, mutex, wifi_evt, last_reason);
            }
#endif
        }

        /* Print periodic stats summary every 30 seconds */
        uint32_t now_ms = GET_TIMESTAMP_MS();
        if ((now_ms - last_stats_print_ms) >= 30000) {
            print_stats_summary(stats, mutex, wifi_evt);
            last_stats_print_ms = now_ms;

#if ENABLE_OLED
            update_oled(stats, mutex, wifi_evt, last_reason);
#endif
        }
    }
}
