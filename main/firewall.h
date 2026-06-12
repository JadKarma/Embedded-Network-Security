/**
 * @file firewall.h
 * @brief Firewall / Analyzer Task - Applies rules to incoming packets
 */

#ifndef FIREWALL_H
#define FIREWALL_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "types.h"

/**
 * @brief Firewall Task FreeRTOS function.
 *
 * Reads packet_event_t from packet_queue, applies firewall rules
 * (blocked ports, oversized, rate limit, port scan detection),
 * creates firewall_decision_t, and pushes results to forward_queue
 * and log_queue.
 *
 * @param pvParameters  Pointer to firewall_task_params_t
 */
void firewall_task(void *pvParameters);

/**
 * @brief Parameters passed to the Firewall Task
 */
typedef struct {
    QueueHandle_t       packet_queue;       /**< Input: packet events from receiver */
    QueueHandle_t       forward_queue;      /**< Output: allowed packets for forwarding */
    QueueHandle_t       log_queue;          /**< Output: all decisions for logging */
    SemaphoreHandle_t   stats_mutex;        /**< Mutex protecting shared stats */
    firewall_stats_t   *stats;              /**< Pointer to shared statistics */
    firewall_rules_t   *rules;             /**< Pointer to active firewall rules */
} firewall_task_params_t;

/**
 * @brief Initialize firewall rules to defaults from app_config.h
 *
 * @param rules  Pointer to rules struct to initialize
 */
void firewall_rules_init_defaults(firewall_rules_t *rules);

/**
 * @brief Reset all firewall statistics to zero.
 *
 * @param stats  Pointer to stats struct to reset
 */
void firewall_stats_reset(firewall_stats_t *stats);

#endif /* FIREWALL_H */
