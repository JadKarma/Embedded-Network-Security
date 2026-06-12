#!/usr/bin/env python3
"""
udp_server.py - Upstream Test Server (UDP + TCP)

Listens for forwarded packets from the ESP32 Firewall Gateway on both
UDP and TCP simultaneously. Run this on the upstream server (e.g.,
friend's laptop).

UDP listener: receives forwarded UDP packets
TCP listener: accepts TCP connections, receives forwarded TCP packets

Usage:
    python udp_server.py [--udp-port PORT] [--tcp-port PORT] [--bind IP]

Example:
    python udp_server.py --udp-port 9000 --tcp-port 9001
"""

import argparse
import socket
import select
import datetime
import sys
import threading


def handle_tcp_client(client_sock, client_addr, packet_counter):
    """Handle a single TCP client connection in a thread."""
    try:
        data = client_sock.recv(4096)
        if data:
            packet_counter[0] += 1
            count = packet_counter[0]
            timestamp = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]

            try:
                text = data.decode("utf-8", errors="replace")
            except Exception:
                text = repr(data[:100])

            print(f"[{timestamp}] TCP Packet #{count}")
            print(f"  From: {client_addr[0]}:{client_addr[1]}")
            print(f"  Size: {len(data)} bytes")
            print(f"  Data: {text[:200]}")
            print()
    except Exception as e:
        print(f"  TCP client error: {e}")
    finally:
        client_sock.close()


def main():
    parser = argparse.ArgumentParser(
        description="Upstream server to receive forwarded packets (UDP + TCP)"
    )
    parser.add_argument(
        "--udp-port", type=int, default=9000,
        help="UDP port to listen on (default: 9000)"
    )
    parser.add_argument(
        "--tcp-port", type=int, default=9001,
        help="TCP port to listen on (default: 9001)"
    )
    parser.add_argument(
        "--bind", type=str, default="0.0.0.0",
        help="IP address to bind to (default: 0.0.0.0)"
    )
    args = parser.parse_args()

    # Create UDP socket
    udp_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp_sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        udp_sock.bind((args.bind, args.udp_port))
    except OSError as e:
        print(f"[ERROR] Cannot bind UDP to {args.bind}:{args.udp_port} - {e}")
        sys.exit(1)

    # Create TCP socket
    tcp_sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    tcp_sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        tcp_sock.bind((args.bind, args.tcp_port))
        tcp_sock.listen(5)
    except OSError as e:
        print(f"[ERROR] Cannot bind TCP to {args.bind}:{args.tcp_port} - {e}")
        udp_sock.close()
        sys.exit(1)

    print("=" * 60)
    print(f"  ESP32 Firewall - Upstream Test Server (UDP + TCP)")
    print(f"  UDP listening on {args.bind}:{args.udp_port}")
    print(f"  TCP listening on {args.bind}:{args.tcp_port}")
    print(f"  Waiting for forwarded packets...")
    print("=" * 60)
    print()

    # Shared mutable counter (list so threads can modify it)
    packet_counter = [0]

    try:
        while True:
            # Use select to monitor both UDP and TCP sockets
            readable, _, _ = select.select([udp_sock, tcp_sock], [], [], 1.0)

            for sock in readable:
                if sock is udp_sock:
                    data, addr = udp_sock.recvfrom(4096)
                    packet_counter[0] += 1
                    count = packet_counter[0]
                    timestamp = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]

                    try:
                        text = data.decode("utf-8", errors="replace")
                    except Exception:
                        text = repr(data[:100])

                    print(f"[{timestamp}] UDP Packet #{count}")
                    print(f"  From: {addr[0]}:{addr[1]}")
                    print(f"  Size: {len(data)} bytes")
                    print(f"  Data: {text[:200]}")
                    print()

                elif sock is tcp_sock:
                    client_sock, client_addr = tcp_sock.accept()
                    # Handle TCP client in a thread to avoid blocking
                    t = threading.Thread(
                        target=handle_tcp_client,
                        args=(client_sock, client_addr, packet_counter),
                        daemon=True
                    )
                    t.start()

    except KeyboardInterrupt:
        print(f"\nServer stopped. Total packets received: {packet_counter[0]}")
    finally:
        udp_sock.close()
        tcp_sock.close()


if __name__ == "__main__":
    main()
