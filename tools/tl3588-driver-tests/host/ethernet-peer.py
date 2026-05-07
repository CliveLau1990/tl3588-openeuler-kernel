#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Host-side peer for TL3588 Ethernet driver tests."""

import argparse
import contextlib
import signal
import socket
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


RAW_MAGIC = b"tl3588-driver-test"
RAW_SEQ_OFF = 14 + len(RAW_MAGIC)
UDP_PAYLOAD = b"tl3588-udp-test"
DEFAULT_HOST_IP = "192.168.1.233"


class PeerState:
    def __init__(self):
        self.lock = threading.Lock()
        self.tcp_requests = 0
        self.udp_packets = 0
        self.raw_echoes = 0
        self.raw_status = "DISABLED"
        self.raw_error = ""

    def inc_tcp(self):
        with self.lock:
            self.tcp_requests += 1

    def inc_udp(self):
        with self.lock:
            self.udp_packets += 1

    def inc_raw(self):
        with self.lock:
            self.raw_echoes += 1

    def set_raw(self, status, error=""):
        with self.lock:
            self.raw_status = status
            self.raw_error = error

    def snapshot(self):
        with self.lock:
            return {
                "tcp_requests": self.tcp_requests,
                "udp_packets": self.udp_packets,
                "raw_echoes": self.raw_echoes,
                "raw_status": self.raw_status,
                "raw_error": self.raw_error,
            }


def parse_ethertype(value):
    ethertype = int(value, 0)
    if ethertype < 0x600 or ethertype > 0xFFFF:
        raise argparse.ArgumentTypeError("ethertype must be in range 0x0600..0xffff")
    return ethertype


def mac_bytes_to_text(mac):
    return ":".join(f"{b:02x}" for b in mac)


def parse_mac_text(value):
    parts = value.split(":")
    if len(parts) != 6:
        raise ValueError(f"invalid MAC address: {value}")
    return bytes(int(part, 16) for part in parts)


def iface_mac(iface):
    path = f"/sys/class/net/{iface}/address"
    with open(path, "r", encoding="ascii") as f:
        return parse_mac_text(f.read().strip())


def advertised_ipv4(bind_host):
    if bind_host not in ("", "0.0.0.0"):
        return bind_host

    probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        probe.connect(("8.8.8.8", 80))
        return probe.getsockname()[0]
    except OSError:
        return socket.gethostbyname(socket.gethostname())
    finally:
        probe.close()


class HttpHandler(BaseHTTPRequestHandler):
    server_version = "TL3588EthernetPeer/1.0"

    def do_GET(self):
        self.server.state.inc_tcp()
        body = b"tl3588 tcp ok\n"
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)
        print(f"TCP PASS: GET {self.path} from {self.client_address[0]}", flush=True)

    def log_message(self, fmt, *args):
        return


class HttpPeer(ThreadingHTTPServer):
    allow_reuse_address = True

    def __init__(self, server_address, state):
        self.state = state
        super().__init__(server_address, HttpHandler)


def udp_echo_loop(bind_host, port, state, stop_event):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind((bind_host, port))
    sock.settimeout(0.5)
    print(f"UDP listening on {bind_host or '0.0.0.0'}:{port}", flush=True)

    with contextlib.closing(sock):
        while not stop_event.is_set():
            try:
                data, addr = sock.recvfrom(2048)
            except socket.timeout:
                continue
            except OSError as exc:
                if stop_event.is_set():
                    break
                print(f"UDP ERROR: {exc}", flush=True)
                break
            sock.sendto(data, addr)
            if data == UDP_PAYLOAD:
                state.inc_udp()
                print(f"UDP PASS: echoed {len(data)} bytes to {addr[0]}:{addr[1]}", flush=True)
            else:
                print(f"UDP INFO: echoed unexpected {len(data)} bytes to {addr[0]}:{addr[1]}", flush=True)


def raw_frame_matches(frame, ethertype):
    if len(frame) < RAW_SEQ_OFF + 4:
        return False
    if struct.unpack("!H", frame[12:14])[0] != ethertype:
        return False
    return frame[14 : 14 + len(RAW_MAGIC)] == RAW_MAGIC


def raw_echo_loop(iface, ethertype, state, stop_event):
    if not sys.platform.startswith("linux"):
        state.set_raw("UNSUPPORTED", "AF_PACKET is only available on Linux")
        return

    try:
        host_mac = iface_mac(iface)
        sock = socket.socket(socket.AF_PACKET, socket.SOCK_RAW, socket.htons(ethertype))
        sock.bind((iface, ethertype))
        sock.settimeout(0.5)
    except OSError as exc:
        state.set_raw("ERROR", str(exc))
        print(f"RAW ERROR: {exc}", flush=True)
        return

    state.set_raw("READY")
    print(
        f"RAW listening on {iface} mac={mac_bytes_to_text(host_mac)} ethertype=0x{ethertype:04x}",
        flush=True,
    )

    with contextlib.closing(sock):
        while not stop_event.is_set():
            try:
                frame = sock.recv(65535)
            except socket.timeout:
                continue
            except OSError as exc:
                if stop_event.is_set():
                    break
                state.set_raw("ERROR", str(exc))
                print(f"RAW ERROR: {exc}", flush=True)
                break

            if not raw_frame_matches(frame, ethertype):
                continue
            dst = frame[0:6]
            src = frame[6:12]
            if dst not in (host_mac, b"\xff\xff\xff\xff\xff\xff"):
                continue

            reply = bytearray(frame)
            reply[0:6] = src
            reply[6:12] = host_mac
            try:
                sock.send(reply)
            except OSError as exc:
                state.set_raw("ERROR", str(exc))
                print(f"RAW ERROR: send failed: {exc}", flush=True)
                break

            seq = struct.unpack("!I", frame[RAW_SEQ_OFF : RAW_SEQ_OFF + 4])[0]
            state.inc_raw()
            print(f"RAW PASS: echoed seq={seq} to {mac_bytes_to_text(src)}", flush=True)


def print_board_commands(args, host_ip, raw_mac):
    env = [
        f"DT_TCP_HOST={host_ip}",
        f"DT_TCP_PORT={args.tcp_port}",
        f"DT_UDP_HOST={host_ip}",
        f"DT_UDP_PORT={args.udp_port}",
        f"DT_NET_TIMEOUT_MS={args.timeout_ms}",
    ]
    if raw_mac:
        env.extend(
            [
                f"DT_ETH_DST_MAC={mac_bytes_to_text(raw_mac)}",
                f"DT_ETH_ETHERTYPE=0x{args.ethertype:04x}",
                f"DT_ETH_RAW_LOOPS={args.raw_loops}",
            ]
        )

    print("")
    print("TL3588 command:")
    print("  " + " ".join(env) + " driver-tests run ethernet")
    print("")
    print("Individual overrides:")
    for item in env:
        print(f"  {item}")
    if not raw_mac:
        print("  RAW: disabled or unsupported; omit DT_ETH_DST_MAC to skip board raw test")
    print("")


def print_summary(state):
    snap = state.snapshot()
    raw = snap["raw_status"]
    if snap["raw_error"]:
        raw = f"{raw} ({snap['raw_error']})"
    print("")
    print("Summary:")
    print(f"  TCP requests: {snap['tcp_requests']}")
    print(f"  UDP payload echoes: {snap['udp_packets']}")
    print(f"  RAW status: {raw}")
    print(f"  RAW echoes: {snap['raw_echoes']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="0.0.0.0", help="IPv4 address to bind TCP/UDP services")
    parser.add_argument("--host-ip", default=DEFAULT_HOST_IP, help="IPv4 address to print for TL3588 commands")
    parser.add_argument("--tcp-port", type=int, default=8080, help="TCP HTTP port")
    parser.add_argument("--udp-port", type=int, default=10007, help="UDP echo port")
    parser.add_argument("--iface", default="", help="Linux interface for raw Ethernet echo")
    parser.add_argument("--ethertype", type=parse_ethertype, default=0x88B5, help="raw Ethernet ethertype")
    parser.add_argument("--timeout-ms", type=int, default=3000, help="TL3588 helper timeout to print")
    parser.add_argument("--raw-loops", type=int, default=1, help="TL3588 raw Ethernet loop count to print")
    parser.add_argument("--require-raw", action="store_true", help="exit nonzero if raw echo is unsupported or unavailable")
    args = parser.parse_args()

    state = PeerState()
    stop_event = threading.Event()
    host_ip = args.host_ip or advertised_ipv4(args.bind)
    raw_mac = None

    if args.iface and sys.platform.startswith("linux"):
        try:
            raw_mac = iface_mac(args.iface)
        except OSError as exc:
            state.set_raw("ERROR", str(exc))
    elif args.iface:
        state.set_raw("UNSUPPORTED", "AF_PACKET is only available on Linux")
    else:
        state.set_raw("DISABLED", "pass --iface on Linux to enable raw echo")

    print_board_commands(args, host_ip, raw_mac)

    httpd = HttpPeer((args.bind, args.tcp_port), state)
    http_thread = threading.Thread(target=httpd.serve_forever, kwargs={"poll_interval": 0.5}, daemon=True)
    udp_thread = threading.Thread(target=udp_echo_loop, args=(args.bind, args.udp_port, state, stop_event), daemon=True)

    print(f"TCP listening on {args.bind}:{args.tcp_port}", flush=True)
    http_thread.start()
    udp_thread.start()

    raw_thread = None
    if args.iface:
        raw_thread = threading.Thread(target=raw_echo_loop, args=(args.iface, args.ethertype, state, stop_event), daemon=True)
        raw_thread.start()
    elif not sys.platform.startswith("linux"):
        state.set_raw("UNSUPPORTED", "AF_PACKET is only available on Linux")

    def stop(signum=None, frame=None):
        stop_event.set()
        httpd.shutdown()

    if hasattr(signal, "SIGTERM"):
        signal.signal(signal.SIGTERM, stop)
    if hasattr(signal, "SIGINT"):
        signal.signal(signal.SIGINT, stop)

    try:
        while not stop_event.is_set():
            time.sleep(0.25)
    except KeyboardInterrupt:
        stop()
    finally:
        stop_event.set()
        httpd.shutdown()
        httpd.server_close()
        http_thread.join(timeout=2)
        udp_thread.join(timeout=2)
        if raw_thread:
            raw_thread.join(timeout=2)

    print_summary(state)
    snap = state.snapshot()
    if args.require_raw and snap["raw_status"] != "READY":
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
