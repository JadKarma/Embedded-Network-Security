#!/usr/bin/env python3
"""
udp_send.py - UDP Packet Sender

Sends UDP packets to the ESP32 Firewall Gateway for testing.
Run this on a laptop connected to the ESP32_FIREWALL Wi-Fi network.

Usage:
    python udp_send.py --target 192.168.4.1 --port 5000 --count 5 --message "Hello ESP32"
    python udp_send.py --port 5000 --count 10 --size 100 --delay 0.5

Examples:
    # Send 5 normal packets to port 5000
    python udp_send.py --port 5000 --count 5 --message "Test packet"

    # Send to a blocked port (should be blocked by firewall)
    python udp_send.py --port 23 --count 3 --message "Telnet test"

    # Send a large packet (should be blocked as oversized if >1024)
    python udp_send.py --port 5000 --count 1 --size 2000
"""

import argparse
import socket
import time
import sys


def main():
    parser = argparse.ArgumentParser(
        description="Send UDP packets to ESP32 Firewall for testing"
    )
    parser.add_argument(
        "--target", type=str, default="192.168.4.1",
        help="Target IP address (default: 192.168.4.1 = ESP32 AP)"
    )
    parser.add_argument(
        "--port", type=int, default=5000,
        help="Target port (default: 5000)"
    )
    parser.add_argument(
        "--count", type=int, default=5,
        help="Number of packets to send (default: 5)"
    )
    parser.add_argument(
        "--size", type=int, default=0,
        help="Packet payload size in bytes. If set, overrides --message with padding."
    )
    parser.add_argument(
        "--delay", type=float, default=0.5,
        help="Delay between packets in seconds (default: 0.5)"
    )
    parser.add_argument(
        "--message", type=str, default="Hello from test client",
        help="Message string to send (default: 'Hello from test client')"
    )
    args = parser.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    print("=" * 60)
    print(f"  ESP32 Firewall - UDP Packet Sender")
    print(f"  Target: {args.target}:{args.port}")
    print(f"  Count:  {args.count}")
    print(f"  Delay:  {args.delay}s")
    if args.size > 0:
        print(f"  Size:   {args.size} bytes (padded)")
    else:
        print(f"  Msg:    '{args.message}'")
    print("=" * 60)
    print()

    try:
        for i in range(1, args.count + 1):
            if args.size > 0:
                # Generate a padded payload of the specified size
                payload = f"PKT#{i:04d} ".encode("utf-8")
                if len(payload) < args.size:
                    payload += b"X" * (args.size - len(payload))
                else:
                    payload = payload[:args.size]
            else:
                payload = f"{args.message} [pkt#{i}]".encode("utf-8")

            sock.sendto(payload, (args.target, args.port))
            print(f"  [{i}/{args.count}] Sent {len(payload)} bytes to "
                  f"{args.target}:{args.port}")

            if i < args.count:
                time.sleep(args.delay)

        print(f"\nDone. Sent {args.count} packets.")

    except KeyboardInterrupt:
        print("\nSending interrupted.")
    except Exception as e:
        print(f"\n[ERROR] {e}")
        sys.exit(1)
    finally:
        sock.close()


if __name__ == "__main__":
    main()
