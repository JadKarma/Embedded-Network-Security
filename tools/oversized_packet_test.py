#!/usr/bin/env python3
"""
oversized_packet_test.py - Oversized Packet Test

Sends a UDP packet larger than the firewall's MAX_PACKET_SIZE (default: 1024 bytes)
to test the oversized packet blocking rule.

Expected behavior:
    - ESP32 serial monitor: [BLOCK] reason=oversized_packet
    - Upstream server (udp_server.py): receives nothing

Usage:
    python oversized_packet_test.py [--target IP] [--port PORT] [--size SIZE]
"""

import argparse
import socket
import sys


def main():
    parser = argparse.ArgumentParser(
        description="Send an oversized packet to test ESP32 firewall blocking"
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
        "--size", type=int, default=2000,
        help="Payload size in bytes (default: 2000, exceeds 1024 limit)"
    )
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    print("=" * 60)
    print(f"  ESP32 Firewall - Oversized Packet Test")
    print(f"  Target: {args.target}:{args.port}")
    print(f"  Payload size: {args.size} bytes")
    print(f"  Expected: [BLOCK] reason=oversized_packet")
    print("=" * 60)
    print()

    # Build oversized payload
    payload = b"OVERSIZED_TEST " + b"X" * (args.size - 15)
    if len(payload) < args.size:
        payload += b"X" * (args.size - len(payload))

    try:
        sock.sendto(payload, (args.target, args.port))
        print(f"  Sent {len(payload)} bytes to {args.target}:{args.port}")
        print()
        print("Check ESP32 serial monitor for [BLOCK] oversized_packet.")
        print("Check upstream udp_server.py — it should NOT receive this packet.")

    except Exception as e:
        print(f"[ERROR] {e}")
        sys.exit(1)
    finally:
        sock.close()


if __name__ == "__main__":
    main()
