#!/usr/bin/env python3
"""
tcp_send.py - TCP Packet Sender

Sends TCP packets to the ESP32 Firewall Gateway for testing.
Run this on a laptop connected to the ESP32_FIREWALL Wi-Fi network.

Each --count iteration opens a new TCP connection to the ESP32,
sends the message, then closes the connection.

Usage:
    python tcp_send.py --target 192.168.4.1 --port 8080 --count 5 --message "Hello TCP"

Examples:
    # Send 5 normal TCP packets to port 8080
    python tcp_send.py --port 8080 --count 5 --message "TCP test"

    # Send a large TCP packet (should be blocked as oversized if >1024)
    python tcp_send.py --port 8080 --count 1 --size 2000
"""

import argparse
import socket
import time
import sys


def main():
    parser = argparse.ArgumentParser(
        description="Send TCP packets to ESP32 Firewall for testing"
    )
    parser.add_argument(
        "--target", type=str, default="192.168.4.1",
        help="Target IP address (default: 192.168.4.1 = ESP32 AP)"
    )
    parser.add_argument(
        "--port", type=int, default=8080,
        help="Target port (default: 8080 = TCP listen port)"
    )
    parser.add_argument(
        "--count", type=int, default=5,
        help="Number of TCP connections/packets to send (default: 5)"
    )
    parser.add_argument(
        "--size", type=int, default=0,
        help="Packet payload size in bytes. If set, overrides --message with padding."
    )
    parser.add_argument(
        "--delay", type=float, default=0.5,
        help="Delay between connections in seconds (default: 0.5)"
    )
    parser.add_argument(
        "--message", type=str, default="Hello TCP from test client",
        help="Message string to send (default: 'Hello TCP from test client')"
    )
    parser.add_argument(
        "--timeout", type=float, default=3.0,
        help="Connection timeout in seconds (default: 3.0)"
    )
    args = parser.parse_args()

    print("=" * 60)
    print(f"  ESP32 Firewall - TCP Packet Sender")
    print(f"  Target: {args.target}:{args.port}")
    print(f"  Count:  {args.count}")
    print(f"  Delay:  {args.delay}s")
    if args.size > 0:
        print(f"  Size:   {args.size} bytes (padded)")
    else:
        print(f"  Msg:    '{args.message}'")
    print("=" * 60)
    print()

    success_count = 0
    fail_count = 0

    try:
        for i in range(1, args.count + 1):
            # Build payload
            if args.size > 0:
                payload = f"TCP_PKT#{i:04d} ".encode("utf-8")
                if len(payload) < args.size:
                    payload += b"X" * (args.size - len(payload))
                else:
                    payload = payload[:args.size]
            else:
                payload = f"{args.message} [pkt#{i}]".encode("utf-8")

            # Open TCP connection
            sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
            sock.settimeout(args.timeout)

            try:
                sock.connect((args.target, args.port))
                sock.sendall(payload)
                success_count += 1
                print(f"  [{i}/{args.count}] Sent {len(payload)} bytes via TCP to "
                      f"{args.target}:{args.port}")
            except (socket.timeout, ConnectionRefusedError, OSError) as e:
                fail_count += 1
                print(f"  [{i}/{args.count}] FAILED: {e}")
            finally:
                sock.close()

            if i < args.count:
                time.sleep(args.delay)

        print(f"\nDone. Sent: {success_count}, Failed: {fail_count}")

    except KeyboardInterrupt:
        print("\nSending interrupted.")
    except Exception as e:
        print(f"\n[ERROR] {e}")
        sys.exit(1)


if __name__ == "__main__":
    main()
