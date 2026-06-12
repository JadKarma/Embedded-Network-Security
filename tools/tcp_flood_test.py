#!/usr/bin/env python3
"""
tcp_flood_test.py - TCP Rate Limit Test

Sends TCP connections rapidly to trigger the ESP32 firewall's rate-limit
detection for TCP traffic. Each connection sends a small message.

Default: 30 connections in rapid succession (exceeds 20/10s rate limit).

Expected behavior:
    - First ~20 TCP packets: [ALLOW] with reason=normal, proto=TCP
    - Remaining: [ALERT] rate_limit_exceeded, source temp blocked

Usage:
    python tcp_flood_test.py [--target IP] [--port PORT] [--count N]
"""

import argparse
import socket
import time
import sys


def main():
    parser = argparse.ArgumentParser(
        description="TCP flood test for ESP32 firewall rate-limit detection"
    )
    parser.add_argument(
        "--target", type=str, default="192.168.4.1",
        help="Target IP (default: 192.168.4.1)"
    )
    parser.add_argument(
        "--port", type=int, default=8080,
        help="Target TCP port (default: 8080)"
    )
    parser.add_argument(
        "--count", type=int, default=30,
        help="Number of TCP connections to open (default: 30)"
    )
    parser.add_argument(
        "--delay", type=float, default=0.1,
        help="Delay between connections in seconds (default: 0.1)"
    )
    args = parser.parse_args()

    print("=" * 60)
    print(f"  ESP32 Firewall - TCP Flood / Rate Limit Test")
    print(f"  Target: {args.target}:{args.port}")
    print(f"  Connections: {args.count}")
    print(f"  Delay: {args.delay}s")
    print(f"  Expected: Rate-limit alert after ~20 packets")
    print("=" * 60)
    print()

    start_time = time.time()
    success = 0
    fail = 0

    try:
        for i in range(1, args.count + 1):
            payload = f"TCP_FLOOD #{i:04d}".encode("utf-8")

            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(2.0)

            try:
                sock.connect((args.target, args.port))
                sock.sendall(payload)
                success += 1
                elapsed = time.time() - start_time
                print(f"  [{i:3d}/{args.count}] Sent at t={elapsed:.2f}s")
            except (socket.timeout, ConnectionRefusedError, OSError) as e:
                fail += 1
                elapsed = time.time() - start_time
                print(f"  [{i:3d}/{args.count}] FAILED at t={elapsed:.2f}s: {e}")
            finally:
                sock.close()

            if i < args.count and args.delay > 0:
                time.sleep(args.delay)

        elapsed = time.time() - start_time
        print(f"\nDone in {elapsed:.2f}s. Sent: {success}, Failed: {fail}")
        print("Check ESP32 serial monitor for [ALERT] rate_limit_exceeded (proto=TCP).")

    except KeyboardInterrupt:
        print("\nTCP flood test interrupted.")
    except Exception as e:
        print(f"\n[ERROR] {e}")
        sys.exit(1)


if __name__ == "__main__":
    main()
