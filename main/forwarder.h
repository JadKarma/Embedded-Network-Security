/**
 * @file forwarder.h
 * @brief Forwarder Task - Forwards allowed packets to upstream server
 */

#ifndef FORWARDER_H
#define FORWARDER_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "types.h"

/**
 * @brief Forwarder Task FreeRTOS function.
 *
 * Reads allowed firewall_decision_t from forward_queue and sends
 * the payload to the configured upstream test server via UDP.
 *
 * @param pvParameters  Pointer to forwarder_task_params_t
 */
void forwarder_task(void *pvParameters);

/**
 * @brief Parameters passed to the Forwarder Task
 */
typedef struct {
    QueueHandle_t       forward_queue;      /**< Input: allowed packet decisions */
    QueueHandle_t       log_queue;          /**< Output: forwarding result logs */
    SemaphoreHandle_t   stats_mutex;        /**< Mutex protecting shared stats */
    firewall_stats_t   *stats;              /**< Pointer to shared statistics */
} forwarder_task_params_t;

#endif /* FORWARDER_H */
