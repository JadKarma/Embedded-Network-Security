/**
 * @file wifi_manager.c
 * @brief Wi-Fi Manager Task implementation
 *
 * Initializes ESP32 in AP+STA mode:
 *   - SoftAP creates "ESP32_FIREWALL" network for client devices
 *   - STA connects to configured upstream hotspot for internet/uplink
 *   - Optionally enables NAPT for full NAT gateway functionality
 */

#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "nvs_flash.h"
#include "lwip/ip4_addr.h"

#include "app_config.h"
#include "wifi_manager.h"

/* =============================================================================
 * Private State
 * ============================================================================= */

static const char *TAG = TAG_WIFI;

/** Event group handle (passed in from main) */
static EventGroupHandle_t s_wifi_event_group = NULL;

/** STA retry counter */
static int s_sta_retry_count = 0;

/** Stored STA IP address string */
static char s_sta_ip_str[16] = "0.0.0.0";

/** esp_netif handles */
static esp_netif_t *s_netif_ap  = NULL;
static esp_netif_t *s_netif_sta = NULL;

/* =============================================================================
 * Wi-Fi Event Handler
 * ============================================================================= */

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_AP_START:
                ESP_LOGI(TAG, "SoftAP started. SSID: %s", AP_SSID);
                xEventGroupSetBits(s_wifi_event_group, WIFI_AP_STARTED_BIT);
                break;

            case WIFI_EVENT_AP_STACONNECTED: {
                wifi_event_ap_staconnected_t *event = (wifi_event_ap_staconnected_t *)event_data;
                ESP_LOGI(TAG, "Client connected to AP. MAC: " MACSTR ", AID: %d",
                         MAC2STR(event->mac), event->aid);
                break;
            }

            case WIFI_EVENT_AP_STADISCONNECTED: {
                wifi_event_ap_stadisconnected_t *event = (wifi_event_ap_stadisconnected_t *)event_data;
                ESP_LOGI(TAG, "Client disconnected from AP. MAC: " MACSTR ", AID: %d",
                         MAC2STR(event->mac), event->aid);
                break;
            }

            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "STA started. Connecting to: %s", STA_SSID);
                esp_wifi_connect();
                break;

            case WIFI_EVENT_STA_CONNECTED:
                ESP_LOGI(TAG, "STA connected to upstream AP: %s", STA_SSID);
                xEventGroupSetBits(s_wifi_event_group, WIFI_STA_CONNECTED_BIT);
                s_sta_retry_count = 0;
                break;

            case WIFI_EVENT_STA_DISCONNECTED:
                ESP_LOGW(TAG, "STA disconnected from upstream AP");
                xEventGroupClearBits(s_wifi_event_group,
                                     WIFI_STA_CONNECTED_BIT | WIFI_STA_GOT_IP_BIT);
                snprintf(s_sta_ip_str, sizeof(s_sta_ip_str), "0.0.0.0");

                if (s_sta_retry_count < STA_MAX_RETRY) {
                    s_sta_retry_count++;
                    ESP_LOGI(TAG, "STA reconnect attempt %d/%d...", s_sta_retry_count, STA_MAX_RETRY);
                    vTaskDelay(pdMS_TO_TICKS(2000));
                    esp_wifi_connect();
                } else {
                    ESP_LOGE(TAG, "STA max retries reached. Will keep trying periodically...");
                    /* Reset counter and try again after a longer delay */
                    s_sta_retry_count = 0;
                    vTaskDelay(pdMS_TO_TICKS(10000));
                    esp_wifi_connect();
                }
                break;

            default:
                break;
        }
    } else if (event_base == IP_EVENT) {
        switch (event_id) {
            case IP_EVENT_STA_GOT_IP: {
                ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
                snprintf(s_sta_ip_str, sizeof(s_sta_ip_str), IPSTR,
                         IP2STR(&event->ip_info.ip));
                ESP_LOGI(TAG, "STA got IP: %s", s_sta_ip_str);
                xEventGroupSetBits(s_wifi_event_group, WIFI_STA_GOT_IP_BIT);

#if ENABLE_NAPT
                /* Enable NAPT on the SoftAP interface so clients can route
                 * through ESP32 to the upstream network */
                ESP_LOGI(TAG, "Enabling NAPT on AP interface...");
                esp_netif_t *ap_netif = s_netif_ap;
                if (ap_netif) {
                    /* ip_napt_enable is available in ESP-IDF v5.x with
                     * CONFIG_LWIP_IPV4_NAPT=y. If not available, this
                     * section will cause a build error — set ENABLE_NAPT=0. */
#if defined(CONFIG_LWIP_IPV4_NAPT)
                    esp_netif_ip_info_t ip_info;
                    esp_netif_get_ip_info(ap_netif, &ip_info);
                    ip_napt_enable(ip_info.ip.addr, 1);
                    ESP_LOGI(TAG, "NAPT enabled on AP interface");
#else
                    ESP_LOGW(TAG, "NAPT requested but CONFIG_LWIP_IPV4_NAPT not available");
#endif
                }
#endif
                break;
            }

            case IP_EVENT_AP_STAIPASSIGNED: {
                ip_event_ap_staipassigned_t *event = (ip_event_ap_staipassigned_t *)event_data;
                ESP_LOGI(TAG, "AP assigned IP to client: " IPSTR, IP2STR(&event->ip));
                break;
            }

            default:
                break;
        }
    }
}

/* =============================================================================
 * Wi-Fi Initialization
 * ============================================================================= */

static void wifi_init_ap_sta(void)
{
    /* Create default network interfaces */
    s_netif_ap  = esp_netif_create_default_wifi_ap();
    s_netif_sta = esp_netif_create_default_wifi_sta();

    /* Initialize Wi-Fi with default config */
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* Register event handlers */
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));

    /* ---- Configure SoftAP ---- */
    wifi_config_t ap_config = {
        .ap = {
            .ssid           = AP_SSID,
            .ssid_len       = strlen(AP_SSID),
            .channel        = AP_CHANNEL,
            .password       = AP_PASSWORD,
            .max_connection = AP_MAX_CONNECTIONS,
            .authmode       = WIFI_AUTH_WPA2_PSK,
            .pmf_cfg = {
                .required   = false,
            },
        },
    };

    /* If password is empty, use open auth */
    if (strlen(AP_PASSWORD) == 0) {
        ap_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    /* ---- Configure STA ---- */
    wifi_config_t sta_config = {
        .sta = {
            .ssid       = STA_SSID,
            .password   = STA_PASSWORD,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    /* Set mode to AP+STA */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_config));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_config));

    /* Start Wi-Fi */
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Wi-Fi initialized in AP+STA mode");
    ESP_LOGI(TAG, "  AP SSID: %s, Password: %s", AP_SSID, AP_PASSWORD);
    ESP_LOGI(TAG, "  AP IP: 192.168.4.1");
    ESP_LOGI(TAG, "  STA connecting to: %s", STA_SSID);
}

/* =============================================================================
 * Public API
 * ============================================================================= */

void wifi_manager_task(void *pvParameters)
{
    s_wifi_event_group = (EventGroupHandle_t)pvParameters;

    ESP_LOGI(TAG, "==============================================");
    ESP_LOGI(TAG, "  ESP32 Firewall Gateway - Wi-Fi Manager");
    ESP_LOGI(TAG, "==============================================");

    /* Initialize NVS (required for Wi-Fi) */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    ESP_LOGI(TAG, "NVS initialized");

    /* Initialize TCP/IP stack */
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_LOGI(TAG, "TCP/IP stack initialized");

    /* Create default event loop */
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_LOGI(TAG, "Event loop created");

    /* Initialize and start Wi-Fi AP+STA */
    wifi_init_ap_sta();

    /* Wait for AP to start */
    ESP_LOGI(TAG, "Waiting for AP to start...");
    xEventGroupWaitBits(s_wifi_event_group, WIFI_AP_STARTED_BIT,
                        pdFALSE, pdTRUE, portMAX_DELAY);
    ESP_LOGI(TAG, "AP is ready. Clients can connect to: %s", AP_SSID);

    /* Keep task alive to monitor connection state */
    while (1) {
        EventBits_t bits = xEventGroupGetBits(s_wifi_event_group);

        bool sta_connected = (bits & WIFI_STA_GOT_IP_BIT) != 0;

        /* Periodic status report */
        ESP_LOGI(TAG, "[STATUS] AP: ACTIVE | STA: %s | STA_IP: %s",
                 sta_connected ? "CONNECTED" : "DISCONNECTED",
                 s_sta_ip_str);

        vTaskDelay(pdMS_TO_TICKS(15000));  /* Report every 15 seconds */
    }
}

void wifi_manager_get_sta_ip_str(char *buf, size_t buf_len)
{
    strncpy(buf, s_sta_ip_str, buf_len - 1);
    buf[buf_len - 1] = '\0';
}

bool wifi_manager_is_sta_connected(EventGroupHandle_t wifi_event_group)
{
    EventBits_t bits = xEventGroupGetBits(wifi_event_group);
    return (bits & WIFI_STA_GOT_IP_BIT) != 0;
}
