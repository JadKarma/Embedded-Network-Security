# ESP32 Firewall Gateway — FreeRTOS Network Traffic Analyzer

A FreeRTOS-based embedded network traffic analyzer and firewall gateway for ESP32. Built as a university Real-Time Operating Systems project.

## 📋 Project Goal

Build a simplified mini firewall/gateway on an ESP32 that:
- Creates a Wi-Fi access point for client devices
- Receives real UDP/TCP network traffic
- Inspects packet metadata (source IP, port, protocol, size)
- Applies firewall rules (blocked ports, oversized packets, rate limiting, port-scan detection)
- Forwards allowed traffic to an upstream test server
- Logs all decisions via serial monitor and optional OLED display

> **Note:** This is an educational/defensive project only. It is not an enterprise firewall. It handles controlled test traffic on a local lab network.

---

## 🔧 Hardware

| Component | Details |
|-----------|---------|
| Board | ProRock ESP32 OLED WiFi Bluetooth 0.96 |
| MCU | ESP32-WROOM-32 |
| Display | Built-in 0.96" OLED (SSD1306, I2C) — **optional** |
| USB | CP2102 USB-UART via Micro-USB |
| Extras | None required (no external LEDs, resistors, or modules) |

---

## 📦 Software Prerequisites

1. **ESP-IDF** v5.x (v5.1 or later recommended)
   - [Installation Guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/)
2. **Python 3.7+** (for test scripts)
3. **USB driver** for CP2102 (usually auto-installed)

---

## 📁 Project Structure

```
esp32_firewall/
├── CMakeLists.txt              # Top-level ESP-IDF project file
├── sdkconfig.defaults          # Default SDK configuration
├── README.md                   # This file
├── main/
│   ├── CMakeLists.txt          # Main component registration
│   ├── main.c                  # App entry: creates tasks, queues, mutex
│   ├── app_config.h            # All configurable parameters
│   ├── types.h                 # Shared data structures & enums
│   ├── wifi_manager.h/.c       # Task 1: Wi-Fi AP+STA management
│   ├── packet_receiver.h/.c    # Task 2: UDP/TCP socket listener
│   ├── firewall.h/.c           # Task 3: Firewall rules engine
│   ├── forwarder.h/.c          # Task 4: UDP packet forwarder
│   ├── logger_display.h/.c     # Task 5: Serial logging + OLED
│   └── oled_ssd1306.h/.c       # SSD1306 OLED driver (optional)
└── tools/
    ├── udp_server.py           # Upstream receiver (friend's laptop)
    ├── udp_send.py             # General packet sender
    ├── flood_test.py           # Rate-limit trigger test
    ├── port_scan_sim.py        # Port-scan detection test
    └── oversized_packet_test.py # Oversized packet test
```

---

## ⚙️ Configuration

### Wi-Fi Credentials

Edit `main/app_config.h`:

```c
/* SoftAP — clients connect here */
#define AP_SSID             "ESP32_FIREWALL"
#define AP_PASSWORD         "firewall123"

/* Station — ESP32 connects to this upstream hotspot */
#define STA_SSID            "YourHotspotSSID"    // <-- Change this
#define STA_PASSWORD        "YourHotspotPassword" // <-- Change this
```

### Upstream Test Server

```c
#define UPSTREAM_SERVER_IP      "192.168.1.100"  // <-- Friend's laptop IP
#define UPSTREAM_SERVER_PORT    9000
```

### Firewall Rules (Defaults)

| Parameter | Default | Description |
|-----------|---------|-------------|
| `DEFAULT_MAX_PACKET_SIZE` | 1024 | Max allowed packet payload in bytes |
| `DEFAULT_RATE_LIMIT_COUNT` | 20 | Max packets per source IP in window |
| `DEFAULT_RATE_LIMIT_WINDOW_MS` | 10000 | Rate limit window (10 seconds) |
| `DEFAULT_PORT_SCAN_UNIQUE_PORTS` | 5 | Unique port threshold for scan detection |
| `DEFAULT_PORT_SCAN_WINDOW_MS` | 10000 | Port scan detection window (10 seconds) |
| `DEFAULT_FIREWALL_ENABLED` | 1 | Master enable/disable switch |
| Blocked ports | 21, 23, 25 | FTP, Telnet, SMTP |

### OLED Display (Optional)

```c
#define ENABLE_OLED         0       // Set to 1 to enable
#define OLED_SDA_GPIO       4       // Adjust to your board
#define OLED_SCL_GPIO       15      // Adjust to your board
#define OLED_RST_GPIO       16      // Set to -1 if no reset pin
```

---

## 🔨 Build & Flash

```bash
# 1. Open ESP-IDF terminal / activate ESP-IDF environment

# 2. Navigate to project directory
cd "Network traffic analyzer with Embedded Firewall"

# 3. Set target to ESP32
idf.py set-target esp32

# 4. (Optional) Open menuconfig to verify settings
idf.py menuconfig

# 5. Build the project
idf.py build

# 6. Flash and open serial monitor (replace COM_PORT with your port)
idf.py -p COM_PORT flash monitor

# Example on Windows:
idf.py -p COM3 flash monitor

# Example on Linux:
idf.py -p /dev/ttyUSB0 flash monitor
```

**Serial baud rate:** 115200 (configured in sdkconfig.defaults)

---

## 🌐 Network Setup

```
┌──────────────────┐     Wi-Fi AP          ┌──────────────────┐
│                  │  "ESP32_FIREWALL"      │                  │
│   Your Laptop    │ ◄──────────────────►   │   ESP32 Board    │
│  192.168.4.2     │   (DHCP assigned)      │  AP: 192.168.4.1 │
│                  │                        │  STA: via hotspot │
└──────────────────┘                        └────────┬─────────┘
                                                     │ Wi-Fi STA
                                                     │ (uplink)
                                                     ▼
                                            ┌──────────────────┐
                                            │  Phone Hotspot   │
                                            │  or Friend's AP  │
                                            └────────┬─────────┘
                                                     │
                                                     ▼
                                            ┌──────────────────┐
                                            │ Friend's Laptop  │
                                            │ (Upstream Server) │
                                            │ udp_server.py    │
                                            │ port 9000        │
                                            └──────────────────┘
```

### Steps

1. Flash the ESP32 and open serial monitor
2. On your **phone**: create a Wi-Fi hotspot (or use friend's laptop as AP)
3. Verify ESP32 serial monitor shows `STA got IP: x.x.x.x`
4. On **friend's laptop**: note its IP, start `udp_server.py`
5. Update `UPSTREAM_SERVER_IP` in `app_config.h` and re-flash (or use the IP it got)
6. On **your laptop**: connect to Wi-Fi network `ESP32_FIREWALL` (password: `firewall123`)
7. Your laptop should get IP `192.168.4.x` via DHCP
8. Run test scripts from your laptop

---

## 🧪 Testing

### Test 1: Normal Traffic (ALLOW)

```bash
# On upstream server (friend's laptop):
python tools/udp_server.py --port 9000

# On your laptop (connected to ESP32_FIREWALL):
python tools/udp_send.py --target 192.168.4.1 --port 5000 --count 5 --message "Hello"
```

**Expected:**
- ESP32 serial: `[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=xx reason=normal forwarded=yes`
- `udp_server.py` receives 5 forwarded packets

### Test 2: Blocked Port (BLOCK)

```bash
python tools/udp_send.py --target 192.168.4.1 --port 23 --count 3 --message "Telnet"
```

**Expected:**
- ESP32 serial: `[BLOCK] ... dst_port=23 ... reason=forbidden_port_telnet forwarded=no`
- `udp_server.py` receives **nothing**

### Test 3: Oversized Packet (BLOCK)

```bash
python tools/oversized_packet_test.py
```

**Expected:**
- ESP32 serial: `[BLOCK] ... size=2000 reason=oversized_packet forwarded=no`
- `udp_server.py` receives **nothing**

### Test 4: Rate Limit Flood (ALERT)

```bash
python tools/flood_test.py --count 30 --delay 0.1
```

**Expected:**
- First ~20 packets: `[ALLOW]`
- After 20: `[ALERT] ... reason=rate_limit_exceeded count=21 window_ms=10000`
- Source gets temporarily blocked for 30 seconds

### Test 5: Port Scan Simulation (ALERT + BLOCK)

```bash
python tools/port_scan_sim.py
```

**Expected:**
- Ports 21, 23, 25: `[BLOCK] ... reason=forbidden_port_*`
- After 5+ unique ports: `[ALERT] ... reason=port_scan_like_behavior unique_ports=6`

---

## 🏗️ FreeRTOS Architecture

### Tasks

| # | Task | Priority | Stack | Role |
|---|------|----------|-------|------|
| 1 | Wi-Fi Manager | 5 | 4096B | AP+STA init, connection management, NAPT |
| 2 | Packet Receiver | 4 | 4096B | UDP/TCP socket listener, metadata extraction |
| 3 | Firewall Analyzer | 3 | 4096B | Rule evaluation, decision making |
| 4 | Forwarder | 3 | 4096B | Forward allowed packets to upstream |
| 5 | Logger/Display | 2 | 4096B | Serial logging, OLED display |

### Inter-Task Communication

| Mechanism | Description |
|-----------|-------------|
| `packet_queue` (depth 32) | Receiver → Firewall: `packet_event_t` |
| `forward_queue` (depth 16) | Firewall → Forwarder: `firewall_decision_t` (allowed only) |
| `log_queue` (depth 32) | Firewall → Logger: `firewall_decision_t` (all decisions) |
| `stats_mutex` | Protects shared `firewall_stats_t` |
| `wifi_event_group` | Bits: AP_STARTED, STA_CONNECTED, STA_GOT_IP |

### Data Flow

```
Laptop → [UDP/TCP] → Packet Receiver → packet_queue → Firewall Analyzer
                                                          │
                                              ┌───────────┴───────────┐
                                              ▼                       ▼
                                        forward_queue            log_queue
                                              │                       │
                                              ▼                       ▼
                                          Forwarder             Logger/Display
                                              │                       │
                                              ▼                       ▼
                                      Upstream Server          Serial + OLED
```

---

## 🔒 Firewall Rules

1. **Forbidden Port Blocking**: Drops packets to ports 21 (FTP), 23 (Telnet), 25 (SMTP)
2. **Oversized Packet Blocking**: Drops packets with payload > 1024 bytes
3. **Rate-Limit Detection**: If a source sends >20 packets in 10s, raises alert and temporarily blocks
4. **Port-Scan Detection**: If a source contacts >5 unique ports in 10s, raises alert
5. **Temporary Blocking**: Offending sources are blocked for 30 seconds
6. **Firewall Enable/Disable**: When disabled, all packets are allowed with reason `ALLOW_FIREWALL_DISABLED`

---

## 📊 Serial Output Examples

```
[ALLOW] src=192.168.4.2:53000 dst_port=5000 proto=UDP size=120 reason=normal forwarded=yes
[BLOCK] src=192.168.4.2:53001 dst_port=23 proto=UDP size=80 reason=forbidden_port_telnet forwarded=no
[BLOCK] src=192.168.4.2:53002 dst_port=5000 proto=UDP size=2000 reason=oversized_packet forwarded=no
[ALERT] src=192.168.4.2:53003 dst_port=5000 proto=UDP size=50 reason=rate_limit_exceeded count=25 window_ms=10000 forwarded=no
[ALERT] src=192.168.4.2:53004 dst_port=8080 proto=UDP size=50 reason=port_scan_like_behavior unique_ports=6 window_ms=10000 forwarded=no
```

### Periodic Status Summary

```
============== ESP32 FIREWALL STATUS ==============
  AP IP:         192.168.4.1
  STA Status:    CONNECTED
  STA IP:        192.168.1.50
  ---
  Total Packets: 120
  Allowed:       95
  Blocked:       25
    Oversized:   3
    Forbidden:   10
    Rate Limit:  7
    Port Scan:   5
  Forwarded OK:  95
  Forward Errs:  0
===================================================
```

---

## 📺 OLED Display

When enabled (`ENABLE_OLED=1`), the OLED shows:

```
ESP32 FIREWALL
AP: 192.168.4.1
STA: Connected
Total: 120
Allow: 95
Block: 25
Last: Port 23
```

### OLED Pin Configuration

The ProRock ESP32 OLED board typically uses one of these pin mappings:

| Variant | SDA | SCL | RST |
|---------|-----|-----|-----|
| A (most common) | GPIO 4 | GPIO 15 | GPIO 16 |
| B | GPIO 5 | GPIO 4 | GPIO 16 |
| C (external) | GPIO 21 | GPIO 22 | -1 (none) |

**To verify your board's pins:**
1. Check the board's silkscreen or schematic
2. Look for I2C labels on the PCB
3. Try Variant A first (the default in `app_config.h`)
4. If OLED doesn't work, try other variants

**If OLED doesn't work:** The project works perfectly fine with serial output only. Set `ENABLE_OLED=0`.

---

## ⚠️ Limitations

- **Simplified firewall**: This is not an enterprise-grade firewall. It handles controlled test traffic.
- **Controlled UDP/TCP**: Only traffic explicitly sent to the ESP32's listening ports is analyzed.
- **No deep packet inspection**: Only packet metadata (IP, port, size, rate) is inspected.
- **No encryption/decryption**: Packets are not encrypted or decrypted.
- **UDP forwarding only**: TCP forwarding is best-effort (simple one-shot connections).
- **NAT is optional**: Full NAT/NAPT depends on ESP-IDF version and is not required for core functionality.
- **No transparent bridging**: The ESP32 does not transparently intercept all traffic; it acts as an explicit endpoint/gateway.
- **Local lab use only**: Designed for testing on your own devices.

---

## 🔧 NAT/NAPT (Optional Extension)

If your ESP-IDF version supports NAPT (`CONFIG_LWIP_IPV4_NAPT=y`):

1. Set `ENABLE_NAPT=1` in `app_config.h`
2. Ensure `sdkconfig.defaults` has:
   ```
   CONFIG_LWIP_IP_FORWARD=y
   CONFIG_LWIP_IPV4_NAPT=y
   ```
3. Rebuild and flash
4. Your laptop can then use the ESP32 as a gateway to reach the internet through the STA uplink

**If NAPT is not available** in your ESP-IDF version, the project still works fully using the controlled UDP forwarding approach described above.

---

## 📝 License

Educational project. For university coursework only.

---

## 🙏 Acknowledgments

- ESP-IDF by Espressif Systems
- FreeRTOS by Richard Barry / Amazon
- lwIP lightweight TCP/IP stack
