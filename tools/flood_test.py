#!/usr/bin/env python3
"""
flood_test.py - Rate Limit Test

Sends packets rapidly to trigger the ESP32 firewall's rate-limit detection.
Default: 30 packets in rapid succession (exceeds the 20 packets / 10s limit).

Expected behavior:
    - First ~20 packets: [ALLOW] with reason=normal
    - Remaining packets: [ALERT] with reason=rate_limit_exceeded
    - After alert: source gets temporarily blocked

Usage:
    python flood_test.py [--target IP] [--port PORT] [--count N] [--delay SECS]
"""

import argparse
import socket
import time
import sys


def main():
    parser = argparse.ArgumentParser(
        description="Flood test to trigger ESP32 firewall rate-limit detection"
    )
    parser.add_argument(
        "--target", type=str, default="192.168.4.1",
        help="Target IP (default: 192.168.4.1)"
    )
    parser.add_argument(
        "--port", type=int, default=5000,
        help="Target port (default: 5000)"
    )
    parser.add_argument(
        "--count", type=int, default=30,
        help="Number of packets to send (default: 30)"
    )
    parser.add_argument(
        "--delay", type=float, default=0.1,
        help="Delay between packets in seconds (default: 0.1)"
    )
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    print("=" * 60)
    print(f"  ESP32 Firewall - Flood / Rate Limit Test")
    print(f"  Target: {args.target}:{args.port}")
    print(f"  Packets: {args.count}")
    print(f"  Delay: {args.delay}s")
    print(f"  Expected: Rate-limit alert after ~20 packets in 10s")
    print("=" * 60)
    print()

    start_time = time.time()

    try:
        for i in range(1, args.count + 1):
            payload = f"FLOOD_TEST packet #{i:04d}".encode("utf-8")
            sock.sendto(payload, (args.target, args.port))

            elapsed = time.time() - start_time
            print(f"  [{i:3d}/{args.count}] Sent at t={elapsed:.2f}s")

            if i < args.count and args.delay > 0:
                time.sleep(args.delay)

        elapsed = time.time() - start_time
        print(f"\nDone. Sent {args.count} packets in {elapsed:.2f}s.")
        print("Check ESP32 serial monitor for [ALERT] rate_limit_exceeded messages.")

    except KeyboardInterrupt:
        print("\nFlood test interrupted.")
    except Exception as e:
        print(f"\n[ERROR] {e}")
        sys.exit(1)
    finally:
        sock.close()


if __name__ == "__main__":
    main()
