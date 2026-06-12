/**
 * @file app_config.h
 * @brief Central configuration for the ESP32 Firewall Gateway
 *
 * All configurable parameters in one place.
 * Modify these values to match your network setup before building.
 */

#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* =============================================================================
 * Wi-Fi Configuration
 * ============================================================================= */

/** SoftAP (Access Point) settings - clients connect here */
#define AP_SSID             "ESP32_FIREWALL"
#define AP_PASSWORD         "firewall123"
#define AP_CHANNEL          1
#define AP_MAX_CONNECTIONS  4

/** Station (STA) settings - ESP32 connects to this upstream hotspot */
#define STA_SSID            "YourHotspotSSID"
#define STA_PASSWORD        "YourHotspotPassword"
#define STA_MAX_RETRY       10

/* =============================================================================
 * Upstream Test Server Configuration
 * ============================================================================= */

/** IP address of the upstream test server (e.g., friend's laptop) */
#define UPSTREAM_SERVER_IP      "192.168.1.100"

/** UDP port the upstream test server listens on */
#define UPSTREAM_SERVER_PORT        9000

/** TCP port the upstream test server listens on */
#define UPSTREAM_SERVER_TCP_PORT    9001

/* =============================================================================
 * Firewall Rule Defaults
 * ============================================================================= */

/** Maximum allowed packet payload size in bytes */
#define DEFAULT_MAX_PACKET_SIZE         1024

/** Rate limit: max packets per source IP within window */
#define DEFAULT_RATE_LIMIT_COUNT        20

/** Rate limit: time window in milliseconds */
#define DEFAULT_RATE_LIMIT_WINDOW_MS    10000

/** Port scan detection: unique port threshold */
#define DEFAULT_PORT_SCAN_UNIQUE_PORTS  5

/** Port scan detection: time window in milliseconds */
#define DEFAULT_PORT_SCAN_WINDOW_MS     10000

/** Temporary block duration in milliseconds after rate limit triggered */
#define TEMP_BLOCK_DURATION_MS          30000

/** Default firewall enabled state (1=enabled, 0=disabled) */
#define DEFAULT_FIREWALL_ENABLED        1

/** Forbidden/blocked ports */
#define BLOCKED_PORTS_LIST              {21, 23, 25}
#define BLOCKED_PORTS_COUNT             3

/* =============================================================================
 * Listening Ports for Packet Receiver
 * ============================================================================= */

/** Ports the ESP32 listens on for incoming test traffic */
#define LISTEN_PORTS_LIST       {5000, 8080, 21, 23, 25}
#define LISTEN_PORTS_COUNT      5

/** Enable TCP listener on port 8080 (in addition to UDP) */
#define ENABLE_TCP_LISTENER     1
#define TCP_LISTEN_PORT         8080

/* =============================================================================
 * Packet / Buffer Configuration
 * ============================================================================= */

/** Maximum payload bytes to copy into packet_event_t */
#define MAX_PAYLOAD_COPY        256

/** Receive buffer size for sockets */
#define RECV_BUFFER_SIZE        2048

/* =============================================================================
 * FreeRTOS Task Configuration
 * ============================================================================= */

/** Task stack sizes in bytes */
#define WIFI_TASK_STACK_SIZE        4096
#define RECEIVER_TASK_STACK_SIZE    4096
#define FIREWALL_TASK_STACK_SIZE    4096
#define FORWARDER_TASK_STACK_SIZE   4096
#define LOGGER_TASK_STACK_SIZE      4096
#define RULE_MGR_TASK_STACK_SIZE    3072

/** Task priorities (higher = more important) */
#define WIFI_TASK_PRIORITY          5
#define RECEIVER_TASK_PRIORITY      4
#define FIREWALL_TASK_PRIORITY      3
#define FORWARDER_TASK_PRIORITY     3
#define LOGGER_TASK_PRIORITY        2
#define RULE_MGR_TASK_PRIORITY      1

/* =============================================================================
 * Queue Configuration
 * ============================================================================= */

/** Queue depths */
#define PACKET_QUEUE_SIZE       32
#define FORWARD_QUEUE_SIZE      16
#define LOG_QUEUE_SIZE          32

/* =============================================================================
 * Source Tracking
 * ============================================================================= */

/** Maximum number of unique source IPs to track simultaneously */
#define MAX_TRACKED_SOURCES     16

/** Maximum unique ports tracked per source (for port-scan detection) */
#define MAX_TRACKED_PORTS_PER_SOURCE 32

/* =============================================================================
 * OLED Display Configuration
 * ============================================================================= */

/**
 * Set to 1 to enable OLED SSD1306 display.
 * Set to 0 to disable (serial-only output).
 *
 * If your board's OLED pins differ, adjust the GPIO numbers below.
 * Common ProRock ESP32 OLED pin mappings:
 *   Variant A: SDA=4,  SCL=15, RST=16
 *   Variant B: SDA=5,  SCL=4,  RST=16
 *   Variant C: SDA=21, SCL=22, RST=-1 (no reset pin)
 */
#define ENABLE_OLED             0

#define OLED_SDA_GPIO           4
#define OLED_SCL_GPIO           15
#define OLED_RST_GPIO           16      /* Set to -1 if no reset pin */

#define OLED_I2C_ADDR           0x3C
#define OLED_WIDTH              128
#define OLED_HEIGHT             64
#define OLED_I2C_FREQ_HZ       400000

/** OLED refresh interval in milliseconds */
#define OLED_REFRESH_MS         1000

/* =============================================================================
 * NAT/NAPT Configuration
 * ============================================================================= */

/**
 * Set to 1 to enable NAPT (Network Address Port Translation).
 * Requires CONFIG_LWIP_IP_FORWARD=y and CONFIG_LWIP_IPV4_NAPT=y in sdkconfig.
 * If your ESP-IDF version doesn't support NAPT, set to 0.
 */
#define ENABLE_NAPT             0

/* =============================================================================
 * Serial / UART
 * ============================================================================= */

#define SERIAL_BAUD_RATE        115200

/* =============================================================================
 * Logging Tag Prefix
 * ============================================================================= */

#define TAG_MAIN        "MAIN"
#define TAG_WIFI        "WIFI_MGR"
#define TAG_RECEIVER    "PKT_RECV"
#define TAG_FIREWALL    "FIREWALL"
#define TAG_FORWARDER   "FORWARDER"
#define TAG_LOGGER      "LOGGER"
#define TAG_OLED        "OLED"
#define TAG_RULE_MGR    "RULE_MGR"

#endif /* APP_CONFIG_H */
