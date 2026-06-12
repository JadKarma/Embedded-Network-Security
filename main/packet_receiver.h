/**
 * @file packet_receiver.h
 * @brief Packet Receiver Task - Listens on multiple UDP/TCP ports
 */

#ifndef PACKET_RECEIVER_H
#define PACKET_RECEIVER_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"

/**
 * @brief Packet Receiver FreeRTOS task function.
 *
 * Opens UDP sockets on configured test ports (5000, 8080, 21, 23, 25).
 * Uses select() to listen on all sockets simultaneously.
 * On receiving a packet, extracts metadata and pushes packet_event_t
 * into the packet_queue for the Firewall Task.
 *
 * @param pvParameters  Pointer to a struct containing:
 *                      - packet_queue (QueueHandle_t)
 *                      - wifi_event_group (EventGroupHandle_t)
 */
void packet_receiver_task(void *pvParameters);

/**
 * @brief Parameters passed to the Packet Receiver Task
 */
typedef struct {
    QueueHandle_t       packet_queue;       /**< Queue to push packet events into */
    EventGroupHandle_t  wifi_event_group;   /**< Wi-Fi event group to wait for AP ready */
} packet_receiver_params_t;

#endif /* PACKET_RECEIVER_H */
