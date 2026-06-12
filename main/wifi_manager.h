/**
 * @file wifi_manager.h
 * @brief Wi-Fi Manager Task - AP + STA initialization and management
 */

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

/* =============================================================================
 * Wi-Fi Event Group Bits
 * ============================================================================= */

/** SoftAP has started and is ready for client connections */
#define WIFI_AP_STARTED_BIT     BIT0

/** STA has connected to the upstream hotspot */
#define WIFI_STA_CONNECTED_BIT  BIT1

/** STA has obtained an IP address from the upstream hotspot */
#define WIFI_STA_GOT_IP_BIT     BIT2

/* =============================================================================
 * Public API
 * ============================================================================= */

/**
 * @brief Wi-Fi Manager FreeRTOS task function.
 *
 * Initializes NVS, esp_netif, and Wi-Fi in AP+STA mode.
 * Creates the SoftAP network (ESP32_FIREWALL) and connects STA to upstream.
 * Sets event group bits when connections are established.
 * Handles auto-reconnection on STA disconnect.
 * Optionally enables NAPT if configured.
 *
 * @param pvParameters  Pointer to the Wi-Fi event group (EventGroupHandle_t)
 */
void wifi_manager_task(void *pvParameters);

/**
 * @brief Get the STA IP address as a string.
 *
 * @param buf       Buffer to write the IP string into
 * @param buf_len   Length of the buffer
 */
void wifi_manager_get_sta_ip_str(char *buf, size_t buf_len);

/**
 * @brief Check if STA is connected to upstream.
 *
 * @param wifi_event_group  The event group handle
 * @return true if STA is connected and has IP
 */
bool wifi_manager_is_sta_connected(EventGroupHandle_t wifi_event_group);

#endif /* WIFI_MANAGER_H */
