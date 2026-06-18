# ESP32 Firewall Gateway — Usage Guide

A complete step-by-step guide to setting up, flashing, and testing the ESP32 Firewall Gateway project.

---

## 📦 What You Need

| Item | Details |
|------|---------|
| **ESP32 Board** | ProRock ESP32 OLED (or similar ESP32-WROOM-32 board) |
| **USB Cable** | Micro-USB cable to connect the board to your PC |
| **ESP-IDF** | v5.x or v6.x installed ([download here](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/get-started/windows-setup.html)) |
| **Python 3** | For running the test scripts ([download here](https://python.org)) |
| **Phone** | For creating a Wi-Fi hotspot (or a separate router) |
| **Laptop** | To connect to the ESP32's Wi-Fi and send test traffic |

> **Note:** No extra pip libraries are needed — all test scripts use Python built-in modules only.

---

## Step 1: Connect the ESP32

1. Plug your ESP32 board into your PC using the micro-USB cable
2. Open **Device Manager** (press `Win + X` → Device Manager)
3. Look under **"Ports (COM & LPT)"** — you should see something like:
   ```
   Silicon Labs CP210x USB to UART Bridge (COM5)
   ```
4. **Note the COM port** (e.g., `COM5`) — you'll need it for flashing

> If the port doesn't appear, install the CP2102 driver from:
> https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers

---

## Step 2: Configure Your Wi-Fi

Before building, edit `main/app_config.h` with your Wi-Fi credentials:

```c
/** Station (STA) settings - ESP32 connects to this upstream hotspot */
#define STA_SSID     "YourHotspotName"      // ← Your phone hotspot or router name
#define STA_PASSWORD "YourHotspotPassword"   // ← The password
```

Also set the upstream server IP (your PC's IP on the hotspot network):
```c
#define UPSTREAM_SERVER_IP "192.168.1.100"   // ← Your PC's IP address
```

> **Tip:** To find your PC's IP, run `ipconfig` in PowerShell and look for the IPv4 address on the Wi-Fi interface.

---

## Step 3: Build the Firmware

Open the **ESP-IDF terminal** (not regular PowerShell — use the special shortcut installed with ESP-IDF):

```bash
# Navigate to the project folder
cd "C:\Users\jadaz\Documents\Network traffic analyzer with Embedded Firewall"

# Set chip target (only needed once)
idf.py set-target esp32

# Build the firmware
idf.py build
```

The first build takes a few minutes — this is normal.

---

## Step 4: Flash to the ESP32

Your ESP32 needs to be in **download mode** to receive the firmware:

1. **Hold down the BOOT button** on your ESP32
2. While holding BOOT, **press and release the RST button**
3. **Release the BOOT button**
4. Run the flash command immediately:

```bash
idf.py -p COM5 flash monitor
```

> Replace `COM5` with your actual COM port from Step 1.

After flashing, the serial monitor opens automatically. You should see:

```
==============================================
  ESP32 Firewall Gateway - Wi-Fi Manager
==============================================
NVS initialized
TCP/IP stack initialized
Event loop created
SoftAP started. SSID: ESP32_FIREWALL
STA started. Connecting to: YourHotspotName
```

> **To exit the serial monitor:** Press `Ctrl + ]`

---

## Step 5: Set Up the Network

Once the ESP32 is running:

1. **Turn on your phone's Wi-Fi hotspot** (with the SSID and password you configured in Step 2)
2. Watch the serial monitor until you see:
   ```
   STA got IP: x.x.x.x
   ```
   This confirms the ESP32 connected to your hotspot ✅

3. **On your laptop**, connect to the Wi-Fi network **`ESP32_FIREWALL`**
   - Password: `firewall123`
   - Your laptop should get an IP like `192.168.4.2`

### Network Diagram

```
┌──────────────────┐     Wi-Fi AP            ┌──────────────────┐
│                  │  "ESP32_FIREWALL"        │                  │
│   Your Laptop    │ ◄──────────────────►     │   ESP32 Board    │
│  192.168.4.2     │   (password:             │  AP: 192.168.4.1 │
│  (sends traffic) │    firewall123)          │  STA: via hotspot│
└──────────────────┘                          └────────┬─────────┘
                                                       │ Wi-Fi STA
                                                       │ (uplink)
                                                       ▼
                                              ┌──────────────────┐
                                              │  Phone Hotspot   │
                                              │  (your iPhone)   │
                                              └──────────────────┘
```

---

## Step 6: Run the Tests

Open a **new PowerShell window** on your laptop (keep the ESP32 serial monitor open separately).

> **Important:** Your laptop must be connected to `ESP32_FIREWALL` Wi-Fi when running these tests.

All commands below use the full path. You can also `cd` into the project folder first:
```bash
cd "C:\Users\jadaz\Documents\Network traffic analyzer with Embedded Firewall"
```

---

### ✅ Test 1: Normal Traffic (ALLOW)

Sends 5 small UDP packets to port 5000 — these should all be allowed through.

```bash
python tools/udp_send.py --target 192.168.4.1 --port 5000 --count 5 --message "Hello ESP32"
```

**What you should see on the serial monitor:**
```
[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=xx reason=normal forwarded=yes
[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=xx reason=normal forwarded=yes
[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=xx reason=normal forwarded=yes
[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=xx reason=normal forwarded=yes
[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=xx reason=normal forwarded=yes
```

**What this proves:** Normal traffic passes through the firewall ✅

---

### 🚫 Test 2: Blocked Port — Telnet (BLOCK)

Sends packets to port 23 (Telnet) — a forbidden port that the firewall blocks.

```bash
python tools/udp_send.py --target 192.168.4.1 --port 23 --count 3 --message "Telnet attempt"
```

**What you should see on the serial monitor:**
```
[BLOCK] src=192.168.4.2:xxxxx dst_port=23 proto=UDP size=xx reason=forbidden_port_telnet forwarded=no
[BLOCK] src=192.168.4.2:xxxxx dst_port=23 proto=UDP size=xx reason=forbidden_port_telnet forwarded=no
[BLOCK] src=192.168.4.2:xxxxx dst_port=23 proto=UDP size=xx reason=forbidden_port_telnet forwarded=no
```

**What this proves:** The firewall blocks traffic to dangerous ports (21=FTP, 23=Telnet, 25=SMTP) ✅

---

### 🚫 Test 3: Blocked Port — FTP (BLOCK)

```bash
python tools/udp_send.py --target 192.168.4.1 --port 21 --count 3 --message "FTP attempt"
```

**What you should see:**
```
[BLOCK] src=192.168.4.2:xxxxx dst_port=21 proto=UDP size=xx reason=forbidden_port_ftp forwarded=no
```

---

### 📦 Test 4: Oversized Packet (BLOCK)

Sends one packet with a 2000-byte payload — exceeds the 1024-byte limit.

```bash
python tools/oversized_packet_test.py
```

**What you should see on the serial monitor:**
```
[BLOCK] src=192.168.4.2:xxxxx dst_port=5000 proto=UDP size=2000 reason=oversized_packet forwarded=no
```

**What this proves:** Packets larger than 1024 bytes are blocked ✅

---

### 🌊 Test 5: Flood / Rate Limit (ALERT)

Sends 30 packets rapidly (100ms apart) — exceeds the 20 packets/10s rate limit.

```bash
python tools/flood_test.py --count 30 --delay 0.1
```

**What you should see on the serial monitor:**
```
[ALLOW] src=192.168.4.2:xxxxx ... reason=normal ...          ← first ~20 packets
[ALLOW] src=192.168.4.2:xxxxx ... reason=normal ...
... (more ALLOW) ...
[ALERT] src=192.168.4.2:xxxxx ... reason=rate_limit_exceeded count=21 ...  ← ALERT triggered!
[BLOCK] src=192.168.4.2:xxxxx ... reason=source_temp_blocked ...           ← source now blocked
[BLOCK] src=192.168.4.2:xxxxx ... reason=source_temp_blocked ...
```

**What this proves:** The firewall detects flooding and temporarily blocks the source for 30 seconds ✅

> **Note:** After this test, wait 30 seconds before running more tests — your source IP is temporarily blocked!

---

### 🔍 Test 6: Port Scan Simulation (ALERT + BLOCK)

Sends one packet each to ports 21, 23, 25, 80, 443, 5000, 8080 — triggers port scan detection (>5 unique ports).

```bash
python tools/port_scan_sim.py
```

**What you should see on the serial monitor:**
```
[BLOCK] src=192.168.4.2:xxxxx dst_port=21 ... reason=forbidden_port_ftp ...
[BLOCK] src=192.168.4.2:xxxxx dst_port=23 ... reason=forbidden_port_telnet ...
[BLOCK] src=192.168.4.2:xxxxx dst_port=25 ... reason=forbidden_port_smtp ...
[ALLOW] src=192.168.4.2:xxxxx dst_port=5000 ... reason=normal ...
[ALLOW] src=192.168.4.2:xxxxx dst_port=8080 ... reason=normal ...
[ALERT] src=192.168.4.2:xxxxx ... reason=port_scan_like_behavior unique_ports=6 ...
```

**What this proves:** The firewall detects when someone is scanning multiple ports (suspicious behavior) ✅

---

## 🧪 Extra Tests to Try

### TCP Traffic Test

Send TCP packets instead of UDP (uses port 8080):

```bash
python tools/tcp_send.py --target 192.168.4.1 --port 8080 --count 5 --message "Hello TCP"
```

**Expected:** Same `[ALLOW]` messages but with `proto=TCP`

---

### TCP Flood Test

Same as the UDP flood but using TCP connections:

```bash
python tools/tcp_flood_test.py --count 30 --delay 0.1
```

**Expected:** Rate limit triggered after ~20 TCP connections

---

### Custom Payload Size

Send a specific payload size (just under the limit — should be allowed):

```bash
python tools/udp_send.py --port 5000 --count 1 --size 1000
```

Send a packet just over the limit (should be blocked):

```bash
python tools/udp_send.py --port 5000 --count 1 --size 1025
```

---

### Slow Traffic (No Rate Limit)

Send many packets but slowly — should all be allowed since they're within the rate window:

```bash
python tools/udp_send.py --port 5000 --count 30 --delay 1 --message "Slow and steady"
```

---

### Upstream Server (See Forwarded Packets)

If you want to see what the ESP32 forwards to the upstream server, run this on a second PC (or another terminal connected to the same hotspot):

```bash
python tools/udp_server.py --udp-port 9000 --tcp-port 9001
```

This listens for forwarded packets. When you send allowed traffic to the ESP32, the `udp_server.py` will print the forwarded packets. Blocked packets will **not** appear here.

---

## 📊 Understanding the Serial Output

### Decision Format

Every packet gets a decision line:
```
[ACTION] src=IP:PORT dst_port=PORT proto=UDP/TCP size=BYTES reason=REASON forwarded=yes/no
```

| Field | Meaning |
|-------|---------|
| `[ALLOW]` | Packet passed all firewall rules |
| `[BLOCK]` | Packet was dropped by a firewall rule |
| `[ALERT]` | Suspicious behavior detected (rate limit or port scan) |
| `src=` | Source IP and port of the sender |
| `dst_port=` | Destination port the packet was sent to |
| `proto=` | UDP or TCP |
| `size=` | Payload size in bytes |
| `reason=` | Why the decision was made |
| `forwarded=` | Whether the packet was sent to the upstream server |

### Periodic Status Summary

Every 30 seconds, the serial monitor prints a summary:

```
============== ESP32 FIREWALL STATUS ==============
  AP IP:         192.168.4.1
  STA Status:    CONNECTED
  STA IP:        192.168.x.x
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

When enabled, the built-in OLED screen shows live stats:

```
ESP32 FIREWALL
AP: 192.168.4.1
STA: Connected
Total: 120
Allow: 95
Block: 25
Last: forbidden_port
```

The display updates:
- Every 5 packets received
- Immediately on any `[BLOCK]` or `[ALERT]` event
- Every 30 seconds with the status summary

---

## 🔧 Firewall Rules Summary

| # | Rule | Threshold | Action |
|---|------|-----------|--------|
| 1 | Forbidden Port | Ports 21, 23, 25 | `[BLOCK]` |
| 2 | Oversized Packet | > 1024 bytes payload | `[BLOCK]` |
| 3 | Rate Limiting | > 20 packets per source in 10 seconds | `[ALERT]` + temp block 30s |
| 4 | Port Scan Detection | > 5 unique ports per source in 10 seconds | `[ALERT]` |
| 5 | Temporary Block | After rate limit / port scan triggered | `[BLOCK]` for 30 seconds |

All thresholds can be changed in `main/app_config.h`.

---

## ❓ Troubleshooting

| Problem | Solution |
|---------|----------|
| COM port not found | Install CP2102 driver, try a different USB cable |
| `Wrong boot mode` error | Hold BOOT, press RST, release BOOT, then flash |
| `STA disconnected` keeps showing | Check your hotspot SSID/password in `app_config.h` |
| OLED screen blank | Try different GPIO pins (Variant A, B, or C in `app_config.h`) |
| Test scripts fail to connect | Make sure your laptop is on `ESP32_FIREWALL` Wi-Fi, not your regular network |
| All packets show `[BLOCK] source_temp_blocked` | Wait 30 seconds — your IP was temporarily blocked by a previous flood/scan test |
| Build errors | Make sure you're using the ESP-IDF terminal, not regular PowerShell |
