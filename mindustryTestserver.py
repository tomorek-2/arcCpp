#!/usr/bin/env python3
"""Mindustry v8 / build 160 ArcNet pre-world test server.

Implements ArcNet TCP/UDP registration, server discovery, framework ping/keepalive,
TCP framing and basic Mindustry packet decoding. It deliberately does NOT send
WorldStream/assets and does NOT add a player to a game world.

Python 3.9+, standard library only.
"""

import logging
import random
import socket
import struct
import threading
import time
from dataclasses import dataclass, field
from typing import Optional

HOST = "0.0.0.0"
PORT = 6571
BUILD = 160
VERSION_TYPE = "official"
SERVER_NAME = "Mindustry Python Test"
MAP_NAME = "Pre-world test"
DESCRIPTION = "Mindustry v8 Build 160 ArcNet test endpoint"
PLAYER_LIMIT = 0
WAVE = 0
GAMEMODE_SURVIVAL_ORDINAL = 0
MAX_FRAME = 65535
MAX_PACKET = 65535
KEEPALIVE_SECONDS = 8.0

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(message)s",
    datefmt="%H:%M:%S",
)
log = logging.getLogger("MindustryTestServer")

# ArcNet framework message identifiers, after the 0xFE marker.
FW_PING = 0
FW_DISCOVER_HOST = 1
FW_KEEPALIVE = 2
FW_REGISTER_UDP = 3
FW_REGISTER_TCP = 4

PACKET_NAMES = {
    0: "StreamBegin",
    1: "StreamChunk",
    2: "WorldStream",
    3: "ConnectPacket",
    4: "AssetRequirementStream",
    5: "AssetStream",
    6: "TextureStream",
}


def recv_exact(sock: socket.socket, count: int) -> Optional[bytes]:
    """Read exactly count bytes; return None on orderly disconnect."""
    data = bytearray()
    while len(data) < count:
        chunk = sock.recv(count - len(data))
        if not chunk:
            return None
        data.extend(chunk)
    return bytes(data)


def recv_arcnet_frame(sock: socket.socket) -> Optional[bytes]:
    """ArcNet TCP uses a 2-byte big-endian frame-length prefix."""
    header = recv_exact(sock, 2)
    if header is None:
        return None
    length = struct.unpack(">H", header)[0]
    if length == 0:
        raise ValueError("ArcNet sent a zero-length TCP frame")
    payload = recv_exact(sock, length)
    if payload is None:
        raise ConnectionError("peer closed in the middle of a TCP frame")
    return payload


def tcp_frame(payload: bytes) -> bytes:
    if not payload or len(payload) > MAX_FRAME:
        raise ValueError(f"invalid TCP payload size: {len(payload)}")
    return struct.pack(">H", len(payload)) + payload


def framework_message(message_id: int, body: bytes = b"") -> bytes:
    # Mindustry PacketSerializer writes 0xFE before every ArcNet framework message.
    return b"\xfe" + bytes((message_id,)) + body


def fw_register_tcp(connection_id: int) -> bytes:
    return framework_message(FW_REGISTER_TCP, struct.pack(">i", connection_id))


def fw_register_udp(connection_id: int = 0) -> bytes:
    return framework_message(FW_REGISTER_UDP, struct.pack(">i", connection_id))


def fw_keepalive() -> bytes:
    return framework_message(FW_KEEPALIVE)


def fw_ping(ping_id: int, is_reply: bool) -> bytes:
    return framework_message(FW_PING, struct.pack(">iB", ping_id, 1 if is_reply else 0))


def lz4_block_decompress(src: bytes, expected_size: int) -> bytes:
    """Small pure-Python LZ4 block decoder (no frame wrapper)."""
    out = bytearray()
    i = 0
    n = len(src)

    while i < n:
        token = src[i]
        i += 1

        literal_len = token >> 4
        if literal_len == 15:
            while True:
                if i >= n:
                    raise ValueError("truncated LZ4 literal length")
                extra = src[i]
                i += 1
                literal_len += extra
                if extra != 255:
                    break

        if i + literal_len > n:
            raise ValueError("truncated LZ4 literals")
        out.extend(src[i:i + literal_len])
        i += literal_len

        # A final sequence may contain literals only.
        if i >= n:
            break

        if i + 2 > n:
            raise ValueError("truncated LZ4 match offset")
        offset = src[i] | (src[i + 1] << 8)
        i += 2
        if offset == 0 or offset > len(out):
            raise ValueError(f"invalid LZ4 match offset: {offset}")

        match_len = (token & 0x0F) + 4
        if (token & 0x0F) == 15:
            while True:
                if i >= n:
                    raise ValueError("truncated LZ4 match length")
                extra = src[i]
                i += 1
                match_len += extra
                if extra != 255:
                    break

        # Byte-at-a-time copy intentionally supports overlapping LZ4 matches.
        for _ in range(match_len):
            out.append(out[-offset])

        if len(out) > expected_size:
            raise ValueError("LZ4 output exceeds declared packet length")

    if len(out) != expected_size:
        raise ValueError(
            f"LZ4 size mismatch: expected {expected_size}, decoded {len(out)}"
        )
    return bytes(out)


def decode_mindustry_packet(frame: bytes):
    """Return (packet_id, uncompressed_body); framework frames are rejected."""
    if len(frame) < 4:
        raise ValueError(f"Mindustry packet header is too short ({len(frame)} bytes)")
    if frame[0] == 0xFE:
        raise ValueError("framework message passed to game-packet decoder")

    packet_id = frame[0]
    declared_size = struct.unpack(">H", frame[1:3])[0]
    compression = frame[3]
    encoded_body = frame[4:]

    if compression == 0:
        body = encoded_body
        if len(body) != declared_size:
            raise ValueError(
                f"packet length mismatch: header says {declared_size}, got {len(body)}"
            )
    elif compression == 1:
        body = lz4_block_decompress(encoded_body, declared_size)
    else:
        raise ValueError(f"unknown Mindustry compression flag: {compression}")

    return packet_id, body


class PacketReader:
    """Reader for the ConnectPacket fields used by Mindustry v160."""
    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0

    def take(self, size: int) -> bytes:
        if size < 0 or self.pos + size > len(self.data):
            raise ValueError("packet ended while reading a field")
        result = self.data[self.pos:self.pos + size]
        self.pos += size
        return result

    def u8(self) -> int:
        return self.take(1)[0]

    def i32(self) -> int:
        return struct.unpack(">i", self.take(4))[0]

    def java_utf(self) -> str:
        # DataOutput.writeUTF: two-byte byte-count followed by modified UTF-8.
        size = struct.unpack(">H", self.take(2))[0]
        raw = self.take(size)
        # ASCII protocol fields decode identically; replacement keeps malformed
        # or custom-client fields visible without killing the connection.
        return raw.decode("utf-8", errors="replace")

    def nullable_string(self) -> Optional[str]:
        exists = self.u8()
        return self.java_utf() if exists != 0 else None


def parse_connect_packet(body: bytes) -> dict:
    """Parse the stable leading ConnectPacket fields and preserve the tail.

    The v160 source has an asymmetry between ConnectPacket.write/read around
    the UUID CRC. Therefore the server records the raw tail rather than
    pretending every trailing field can be decoded unambiguously.
    """
    reader = PacketReader(body)
    result = {}
    result["version"] = reader.i32()
    result["version_type"] = reader.nullable_string()
    result["name"] = reader.nullable_string()
    result["locale"] = reader.nullable_string()

    # USID is normally another nullable Java-UTF string. Some test clients use
    # a different layout; retain the bytes if that field is malformed.
    usid_start = reader.pos
    try:
        result["usid"] = reader.nullable_string()
    except (ValueError, IndexError):
        result["usid"] = "<could not decode>"
        result["tail_hex"] = body[usid_start:].hex(" ")
        return result

    result["tail_hex"] = body[reader.pos:].hex(" ")
    return result


def discovery_string(value: str, maximum: int) -> bytes:
    raw = value.encode("utf-8")[:maximum]
    return bytes((len(raw),)) + raw


def build_server_discovery_packet() -> bytes:
    """Mindustry NetworkIO.writeServerData() format; raw UDP response."""
    data = bytearray()
    data += discovery_string(SERVER_NAME, 100)
    data += discovery_string(MAP_NAME, 64)
    data += struct.pack(">iii", 0, WAVE, BUILD)
    data += discovery_string(VERSION_TYPE, 32)
    data += bytes((GAMEMODE_SURVIVAL_ORDINAL,))
    data += struct.pack(">i", PLAYER_LIMIT)
    data += discovery_string(DESCRIPTION, 100)
    data += discovery_string("", 50)
    data += struct.pack(">h", PORT)
    return bytes(data)


@dataclass(eq=False)
class ClientSession:
    sock: socket.socket
    address: tuple
    connection_id: int
    send_lock: threading.Lock = field(default_factory=threading.Lock)
    state_lock: threading.Lock = field(default_factory=threading.Lock)
    alive: threading.Event = field(default_factory=threading.Event)
    transport_ready: threading.Event = field(default_factory=threading.Event)
    udp_address: Optional[tuple] = None
    last_send: float = field(default_factory=time.monotonic)
    last_receive: float = field(default_factory=time.monotonic)

    def __post_init__(self):
        self.alive.set()

    def send_payload(self, payload: bytes):
        packet = tcp_frame(payload)
        with self.send_lock:
            if not self.alive.is_set():
                return
            self.sock.sendall(packet)
            self.last_send = time.monotonic()

    def send_framework(self, payload: bytes):
        self.send_payload(payload)

    def close(self):
        if self.alive.is_set():
            self.alive.clear()
            try:
                self.sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            try:
                self.sock.close()
            except OSError:
                pass


class MindustryTestServer:
    def __init__(self, host: str, port: int):
        self.host = host
        self.port = port
        self.tcp_listener = None
        self.udp_socket = None
        self.lock = threading.RLock()
        self.pending = {}       # connection_id -> ClientSession
        self.sessions = set()   # active TCP sessions
        self.udp_sessions = {}  # UDP source address -> ClientSession
        self.running = threading.Event()
        self.discovery_data = build_server_discovery_packet()

    def new_connection_id(self) -> int:
        with self.lock:
            while True:
                candidate = random.randint(-0x80000000, 0x7fffffff)
                if candidate not in self.pending and all(
                        s.connection_id != candidate for s in self.sessions
                ):
                    return candidate

    def start(self):
        self.tcp_listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.tcp_listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.tcp_listener.bind((self.host, self.port))
        self.tcp_listener.listen(64)

        self.udp_socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.udp_socket.bind((self.host, self.port))

        self.running.set()
        log.info("Mindustry v8 Build %d pre-world test server", BUILD)
        log.info("TCP listening on %s:%d", self.host, self.port)
        log.info("UDP listening on %s:%d", self.host, self.port)
        log.info("External dependencies: NONE")
        log.info("World/assets/player insertion: DISABLED")

        threading.Thread(target=self.udp_loop, name="UDP", daemon=True).start()
        threading.Thread(target=self.keepalive_loop, name="KeepAlive", daemon=True).start()

        try:
            while self.running.is_set():
                sock, address = self.tcp_listener.accept()
                sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                self.accept_client(sock, address)
        except KeyboardInterrupt:
            log.info("Ctrl+C received; shutting down")
        finally:
            self.stop()

    def accept_client(self, sock: socket.socket, address: tuple):
        connection_id = self.new_connection_id()
        session = ClientSession(sock=sock, address=address, connection_id=connection_id)
        with self.lock:
            self.pending[connection_id] = session
            self.sessions.add(session)

        try:
            # ArcNet Server.acceptOperation() immediately sends RegisterTCP.
            session.send_framework(fw_register_tcp(connection_id))
        except OSError as exc:
            log.warning("%s failed to send RegisterTCP: %s", address, exc)
            self.remove_session(session)
            return

        log.info("%s TCP accepted; sent RegisterTCP id=%d", address, connection_id)
        threading.Thread(
            target=self.client_loop,
            args=(session,),
            name=f"TCP-{address[1]}",
            daemon=True,
        ).start()

    def client_loop(self, session: ClientSession):
        address = session.address
        try:
            while self.running.is_set() and session.alive.is_set():
                frame = recv_arcnet_frame(session.sock)
                if frame is None:
                    break
                session.last_receive = time.monotonic()
                self.handle_tcp_payload(session, frame)
        except (ConnectionError, OSError) as exc:
            if session.alive.is_set():
                log.info("%s TCP disconnected: %s", address, exc)
        except Exception as exc:
            log.warning("%s TCP handler error: %s", address, exc)
        finally:
            self.remove_session(session)
            log.info("%s disconnected", address)

    def handle_tcp_payload(self, session: ClientSession, frame: bytes):
        if not frame:
            return

        if frame[0] == 0xFE:
            self.handle_framework_tcp(session, frame)
            return

        try:
            packet_id, body = decode_mindustry_packet(frame)
        except Exception as exc:
            log.warning("%s invalid Mindustry packet: %s; hex=%s",
                session.address, exc, frame[:80].hex(" "))
            return

        packet_name = PACKET_NAMES.get(packet_id, f"UnknownPacket({packet_id})")
        log.info("%s received %s id=%d body=%d bytes%s",
            session.address, packet_name, packet_id, len(body),
            " [transport registered]" if session.transport_ready.is_set()
            else " [BEFORE UDP REGISTRATION]")

        if packet_id == 3:
            self.on_connect_packet(session, body)
        else:
            log.info("%s packet body: %s", session.address, body[:96].hex(" "))

    def handle_framework_tcp(self, session: ClientSession, frame: bytes):
        if len(frame) < 2:
            log.warning("%s truncated TCP framework message", session.address)
            return
        message_id = frame[1]

        if message_id == FW_PING:
            if len(frame) != 7:
                log.warning("%s malformed Ping framework message", session.address)
                return
            ping_id, is_reply = struct.unpack(">iB", frame[2:7])
            log.debug("%s TCP Ping id=%d reply=%s", session.address, ping_id, bool(is_reply))
            if not is_reply:
                session.send_framework(fw_ping(ping_id, True))
        elif message_id == FW_KEEPALIVE:
            log.debug("%s TCP KeepAlive", session.address)
        elif message_id == FW_REGISTER_UDP:
            log.debug("%s unexpected TCP RegisterUDP", session.address)
        elif message_id == FW_REGISTER_TCP:
            log.debug("%s unexpected TCP RegisterTCP", session.address)
        elif message_id == FW_DISCOVER_HOST:
            log.info("%s DiscoverHost arrived over TCP (normally UDP)", session.address)
        else:
            log.warning("%s unknown TCP framework message: %s",
                session.address, frame.hex(" "))

    def on_connect_packet(self, session: ClientSession, body: bytes):
        try:
            info = parse_connect_packet(body)
        except Exception as exc:
            log.warning("%s ConnectPacket parse failed: %s", session.address, exc)
            log.info("%s ConnectPacket raw body: %s", session.address, body.hex(" "))
            return

        log.info("%s ConnectPacket: build=%s version=%r name=%r locale=%r usid=%r",
            session.address,
            info.get("version"),
            info.get("version_type"),
            info.get("name"),
            info.get("locale"),
            info.get("usid"))
        if info.get("tail_hex"):
            log.info("%s ConnectPacket trailing bytes: %s",
                session.address, info["tail_hex"][:240])

        # Deliberate stop point: the server records the handshake but does not
        # create/add a Player, send WorldStream or send asset streams.
        log.info("%s PRE-WORLD HANDSHAKE reached; no Player.add(), no world/assets sent",
            session.address)

    def udp_loop(self):
        while self.running.is_set():
            try:
                data, address = self.udp_socket.recvfrom(65535)
            except OSError:
                break
            if not data:
                continue

            if data[0] != 0xFE:
                session = self.udp_sessions.get(address)
                if session is not None:
                    log.debug("%s UDP application datagram: %s", address, data[:80].hex(" "))
                else:
                    log.debug("%s unknown UDP datagram: %s", address, data[:80].hex(" "))
                continue

            if len(data) < 2:
                continue
            message_id = data[1]

            if message_id == FW_DISCOVER_HOST:
                try:
                    self.udp_socket.sendto(self.discovery_data, address)
                    log.info("%s Server discovery request; metadata sent", address)
                except OSError as exc:
                    log.warning("%s discovery response failed: %s", address, exc)

            elif message_id == FW_REGISTER_UDP:
                if len(data) != 6:
                    log.warning("%s malformed RegisterUDP: %s", address, data.hex(" "))
                    continue
                connection_id = struct.unpack(">i", data[2:6])[0]
                with self.lock:
                    session = self.pending.pop(connection_id, None)
                    if session is not None and session.alive.is_set():
                        session.udp_address = address
                        self.udp_sessions[address] = session
                        session.transport_ready.set()

                if session is None:
                    log.warning("%s RegisterUDP for unknown connection id=%d",
                        address, connection_id)
                    continue

                try:
                    # ArcNet Server sends a default RegisterUDP back over TCP (id=0).
                    session.send_framework(fw_register_udp(0))
                    log.info("%s UDP registered for TCP %s (id=%d); transport CONNECTED",
                        address, session.address, connection_id)
                except OSError as exc:
                    log.warning("%s failed to confirm UDP registration: %s", address, exc)
                    self.remove_session(session)

            elif message_id == FW_PING and len(data) == 7:
                ping_id, is_reply = struct.unpack(">iB", data[2:7])
                if not is_reply:
                    self.udp_socket.sendto(fw_ping(ping_id, True), address)

            elif message_id == FW_KEEPALIVE:
                pass
            else:
                log.debug("%s UDP framework message: %s", address, data.hex(" "))

    def keepalive_loop(self):
        while self.running.is_set():
            time.sleep(0.5)
            now = time.monotonic()
            with self.lock:
                sessions = list(self.sessions)
            for session in sessions:
                if (session.alive.is_set() and session.transport_ready.is_set()
                        and now - session.last_send >= KEEPALIVE_SECONDS):
                    try:
                        session.send_framework(fw_keepalive())
                        log.debug("%s sent ArcNet KeepAlive", session.address)
                    except OSError:
                        self.remove_session(session)

    def remove_session(self, session: ClientSession):
        session.close()
        with self.lock:
            self.pending.pop(session.connection_id, None)
            self.sessions.discard(session)
            if session.udp_address is not None:
                self.udp_sessions.pop(session.udp_address, None)

    def stop(self):
        self.running.clear()
        try:
            if self.tcp_listener:
                self.tcp_listener.close()
        except OSError:
            pass
        try:
            if self.udp_socket:
                self.udp_socket.close()
        except OSError:
            pass
        with self.lock:
            sessions = list(self.sessions)
        for session in sessions:
            self.remove_session(session)


def main():
    server = MindustryTestServer(HOST, PORT)
    try:
        server.start()
    except OSError as exc:
        log.error("Could not start server on port %d: %s", PORT, exc)
        log.error("Check whether another Mindustry server is already using this port.")
        raise SystemExit(1)


if __name__ == "__main__":
    main()
