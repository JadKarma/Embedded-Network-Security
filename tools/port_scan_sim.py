#!/usr/bin/env python3
"""
port_scan_sim.py - Port Scan Simulation Test

Sends one UDP packet to each of several ports to trigger the ESP32
firewall's port-scan-like behavior detection.

Targeted ports: 21 (FTP), 23 (Telnet), 25 (SMTP), 80, 443, 5000, 8080

Expected behavior:
    - Ports 21, 23, 25: [BLOCK] with reason=forbidden_port_*
    - After 5+ unique ports contacted: [ALERT] port_scan_like_behavior
    - Allowed ports still work until scan alert triggers

Usage:
    python port_scan_sim.py [--target IP]
"""

import argparse
import socket
import time
import sys


def main():
    parser = argparse.ArgumentParser(
        description="Port scan simulation to trigger ESP32 firewall detection"
    )
    parser.add_argument(
        "--target", type=str, default="192.168.4.1",
        help="Target IP (default: 192.168.4.1)"
    )
    parser.add_argument(
        "--delay", type=float, default=0.3,
        help="Delay between packets in seconds (default: 0.3)"
    )
    args = parser.parse_args()

    # Ports to scan (mix of blocked and allowed)
    ports = [21, 23, 25, 80, 443, 5000, 8080]

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    print("=" * 60)
    print(f"  ESP32 Firewall - Port Scan Simulation Test")
    print(f"  Target: {args.target}")
    print(f"  Ports: {ports}")
    print(f"  Expected: Blocked ports rejected + port-scan alert")
    print(f"            (threshold: >5 unique ports in 10s)")
    print("=" * 60)
    print()

    try:
        for i, port in enumerate(ports, 1):
            payload = f"SCAN_TEST port={port}".encode("utf-8")
            sock.sendto(payload, (args.target, port))
            print(f"  [{i}/{len(ports)}] Sent to port {port}")

            if i < len(ports):
                time.sleep(args.delay)

        print(f"\nDone. Sent packets to {len(ports)} different ports.")
        print("Check ESP32 serial monitor for:")
        print("  - [BLOCK] forbidden_port_ftp/telnet/smtp for ports 21/23/25")
        print("  - [ALERT] port_scan_like_behavior (after 5+ unique ports)")

    except KeyboardInterrupt:
        print("\nPort scan simulation interrupted.")
    except Exception as e:
        print(f"\n[ERROR] {e}")
        sys.exit(1)
    finally:
        sock.close()


if __name__ == "__main__":
    main()
