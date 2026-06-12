/**
 * @file main.c
 * @brief Application entry point for ESP32 Firewall Gateway
 *
 * Creates all FreeRTOS queues, mutexes, event groups, and tasks.
 * This is the orchestrator that wires all components together.
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_log.h"

#include "app_config.h"
#include "types.h"
#include "wifi_manager.h"
#include "packet_receiver.h"
#include "firewall.h"
#include "forwarder.h"
#include "logger_display.h"

static const char *TAG = TAG_MAIN;

/* =============================================================================
 * Global Shared Resources
 * ============================================================================= */

/** FreeRTOS Queues */
static QueueHandle_t packet_queue   = NULL;   /* Receiver -> Firewall */
static QueueHandle_t forward_queue  = NULL;   /* Firewall -> Forwarder */
static QueueHandle_t log_queue      = NULL;   /* Firewall -> Logger   */

/** Mutex for shared statistics */
static SemaphoreHandle_t stats_mutex = NULL;

/** Wi-Fi connection state event group */
static EventGroupHandle_t wifi_event_group = NULL;

/** Shared statistics (protected by stats_mutex) */
static firewall_stats_t shared_stats;

/** Active firewall rules (protected by stats_mutex for runtime changes) */
static firewall_rules_t active_rules;

/* =============================================================================
 * Task Parameter Structs (static so they persist after app_main returns)
 * ============================================================================= */

static packet_receiver_params_t receiver_params;
static firewall_task_params_t   firewall_params;
static forwarder_task_params_t  forwarder_params;
static logger_task_params_t     logger_params;

/* =============================================================================
 * Application Entry Point
 * ============================================================================= */

void app_main(void)
{
    ESP_LOGI(TAG, "========================================================");
    ESP_LOGI(TAG, "  ESP32 Firewall Gateway - FreeRTOS Network Analyzer");
    ESP_LOGI(TAG, "  University RTOS Project");
    ESP_LOGI(TAG, "========================================================");

    /* ---- Initialize shared data ---- */
    firewall_rules_init_defaults(&active_rules);
    firewall_stats_reset(&shared_stats);

    ESP_LOGI(TAG, "Firewall rules initialized (enabled=%d, max_size=%d, rate=%d/%dms)",
             active_rules.firewall_enabled,
             active_rules.max_packet_size,
             active_rules.rate_limit_count,
             (int)active_rules.rate_limit_window_ms);

    /* ---- Create FreeRTOS primitives ---- */

    /* Queues */
    packet_queue = xQueueCreate(PACKET_QUEUE_SIZE, sizeof(packet_event_t));
    if (packet_queue == NULL) {
        ESP_LOGE(TAG, "FATAL: Failed to create packet_queue");
        return;
    }
    ESP_LOGI(TAG, "Created packet_queue (depth=%d)", PACKET_QUEUE_SIZE);

    forward_queue = xQueueCreate(FORWARD_QUEUE_SIZE, sizeof(firewall_decision_t));
    if (forward_queue == NULL) {
        ESP_LOGE(TAG, "FATAL: Failed to create forward_queue");
        return;
    }
    ESP_LOGI(TAG, "Created forward_queue (depth=%d)", FORWARD_QUEUE_SIZE);

    log_queue = xQueueCreate(LOG_QUEUE_SIZE, sizeof(firewall_decision_t));
    if (log_queue == NULL) {
        ESP_LOGE(TAG, "FATAL: Failed to create log_queue");
        return;
    }
    ESP_LOGI(TAG, "Created log_queue (depth=%d)", LOG_QUEUE_SIZE);

    /* Mutex */
    stats_mutex = xSemaphoreCreateMutex();
    if (stats_mutex == NULL) {
        ESP_LOGE(TAG, "FATAL: Failed to create stats_mutex");
        return;
    }
    ESP_LOGI(TAG, "Created stats_mutex");

    /* Event Group */
    wifi_event_group = xEventGroupCreate();
    if (wifi_event_group == NULL) {
        ESP_LOGE(TAG, "FATAL: Failed to create wifi_event_group");
        return;
    }
    ESP_LOGI(TAG, "Created wifi_event_group");

    /* ---- Prepare task parameters ---- */

    receiver_params.packet_queue    = packet_queue;
    receiver_params.wifi_event_group = wifi_event_group;

    firewall_params.packet_queue    = packet_queue;
    firewall_params.forward_queue   = forward_queue;
    firewall_params.log_queue       = log_queue;
    firewall_params.stats_mutex     = stats_mutex;
    firewall_params.stats           = &shared_stats;
    firewall_params.rules           = &active_rules;

    forwarder_params.forward_queue  = forward_queue;
    forwarder_params.log_queue      = log_queue;
    forwarder_params.stats_mutex    = stats_mutex;
    forwarder_params.stats          = &shared_stats;

    logger_params.log_queue         = log_queue;
    logger_params.stats_mutex       = stats_mutex;
    logger_params.stats             = &shared_stats;
    logger_params.wifi_event_group  = wifi_event_group;

    /* ---- Create FreeRTOS Tasks ---- */

    BaseType_t ret;

    /* Task 1: Wi-Fi Manager (highest priority) */
    ret = xTaskCreate(
        wifi_manager_task,
        "wifi_mgr",
        WIFI_TASK_STACK_SIZE,
        (void *)wifi_event_group,
        WIFI_TASK_PRIORITY,
        NULL
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "FATAL: Failed to create Wi-Fi Manager Task");
        return;
    }
    ESP_LOGI(TAG, "Created Task 1: Wi-Fi Manager (priority=%d, stack=%d)",
             WIFI_TASK_PRIORITY, WIFI_TASK_STACK_SIZE);

    /* Task 2: Packet Receiver */
    ret = xTaskCreate(
        packet_receiver_task,
        "pkt_recv",
        RECEIVER_TASK_STACK_SIZE,
        (void *)&receiver_params,
        RECEIVER_TASK_PRIORITY,
        NULL
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "FATAL: Failed to create Packet Receiver Task");
        return;
    }
    ESP_LOGI(TAG, "Created Task 2: Packet Receiver (priority=%d, stack=%d)",
             RECEIVER_TASK_PRIORITY, RECEIVER_TASK_STACK_SIZE);

    /* Task 3: Firewall / Analyzer */
    ret = xTaskCreate(
        firewall_task,
        "firewall",
        FIREWALL_TASK_STACK_SIZE,
        (void *)&firewall_params,
        FIREWALL_TASK_PRIORITY,
        NULL
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "FATAL: Failed to create Firewall Task");
        return;
    }
    ESP_LOGI(TAG, "Created Task 3: Firewall Analyzer (priority=%d, stack=%d)",
             FIREWALL_TASK_PRIORITY, FIREWALL_TASK_STACK_SIZE);

    /* Task 4: Forwarder */
    ret = xTaskCreate(
        forwarder_task,
        "forwarder",
        FORWARDER_TASK_STACK_SIZE,
        (void *)&forwarder_params,
        FORWARDER_TASK_PRIORITY,
        NULL
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "FATAL: Failed to create Forwarder Task");
        return;
    }
    ESP_LOGI(TAG, "Created Task 4: Forwarder (priority=%d, stack=%d)",
             FORWARDER_TASK_PRIORITY, FORWARDER_TASK_STACK_SIZE);

    /* Task 5: Logger / Display */
    ret = xTaskCreate(
        logger_display_task,
        "logger",
        LOGGER_TASK_STACK_SIZE,
        (void *)&logger_params,
        LOGGER_TASK_PRIORITY,
        NULL
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "FATAL: Failed to create Logger/Display Task");
        return;
    }
    ESP_LOGI(TAG, "Created Task 5: Logger/Display (priority=%d, stack=%d)",
             LOGGER_TASK_PRIORITY, LOGGER_TASK_STACK_SIZE);

    ESP_LOGI(TAG, "========================================================");
    ESP_LOGI(TAG, "  All %d tasks created. System starting...", 5);
    ESP_LOGI(TAG, "========================================================");
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "FreeRTOS primitives summary:");
    ESP_LOGI(TAG, "  Queues: packet_queue(%d), forward_queue(%d), log_queue(%d)",
             PACKET_QUEUE_SIZE, FORWARD_QUEUE_SIZE, LOG_QUEUE_SIZE);
    ESP_LOGI(TAG, "  Mutex: stats_mutex (protects firewall_stats_t)");
    ESP_LOGI(TAG, "  EventGroup: wifi_event_group (AP_STARTED, STA_CONNECTED, STA_GOT_IP)");
    ESP_LOGI(TAG, "");

    /* app_main returns — FreeRTOS scheduler continues running all tasks */
}
