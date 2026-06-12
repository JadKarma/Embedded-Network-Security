/**
 * @file logger_display.h
 * @brief Logging / Display Task - Serial logging and optional OLED display
 */

#ifndef LOGGER_DISPLAY_H
#define LOGGER_DISPLAY_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "types.h"

/**
 * @brief Logger/Display Task FreeRTOS function.
 *
 * Reads firewall_decision_t from log_queue, prints formatted logs
 * to the serial monitor, and optionally updates the OLED display
 * with aggregate statistics.
 *
 * @param pvParameters  Pointer to logger_task_params_t
 */
void logger_display_task(void *pvParameters);

/**
 * @brief Parameters passed to the Logger/Display Task
 */
typedef struct {
    QueueHandle_t       log_queue;          /**< Input: firewall decisions to log */
    SemaphoreHandle_t   stats_mutex;        /**< Mutex protecting shared stats */
    firewall_stats_t   *stats;              /**< Pointer to shared statistics */
    EventGroupHandle_t  wifi_event_group;   /**< Wi-Fi event group for status display */
} logger_task_params_t;

#endif /* LOGGER_DISPLAY_H */
