"""Read-only GridTest protocol coordinator; no simulated result is physical evidence.

Run with Python 3.10+: python tools/gridtest_server.py --host 0.0.0.0 --port 8765.
This server refuses scan/drive claims while node capabilities remain inhibited.
"""
import argparse
import asyncio
import json
import logging
import time
from dataclasses import dataclass, field

MAX_FRAME = 4096


@dataclass
class Node:
    """One connection generation; replacement closes the previous socket owner."""
    writer: asyncio.StreamWriter
    session: int = 0
    board_id: int = 0
    seq: int = 0
    pending: dict = field(default_factory=dict)
    request_lock: asyncio.Lock = field(default_factory=asyncio.Lock)

    async def request(self, command, timeout=3.0, **fields):
        """Serialize sequence allocation through completion; never share mutable seq cleanup."""
        async with self.request_lock:
            return await self._request(command, timeout, fields)

    async def _request(self, command, timeout, fields):
        """Send one monotonically sequenced command and await its correlated response."""
        self.seq += 1
        if self.seq > 0xFFFFFFFF:
            raise ConnectionError("Sequence exhausted; reconnect required")
        loop = asyncio.get_running_loop()
        future = loop.create_future()
        sequence = self.seq
        self.pending[sequence] = future
        started = time.monotonic_ns()
        payload = {**fields, "cmd": command, "session": self.session, "seq": sequence}
        try:
            self.writer.write(json.dumps(payload).encode() + b"\n")
            await asyncio.wait_for(self.writer.drain(), timeout)
            response = await asyncio.wait_for(future, timeout)
            logging.info("U%d %s round_trip_us=%d", self.board_id, command,
                         (time.monotonic_ns() - started) // 1000)
            return response.get("response", response)
        finally:
            self.pending.pop(sequence, None)


class Server:
    """Owns node identities and rejects duplicate connection generations."""
    def __init__(self):
        self.nodes = {}
        self.scan_task = None
        self.scanning = False

    async def client(self, reader, writer):
        """Receive bounded frames and resolve only the current session's requests."""
        node = Node(writer)
        worker = None
        try:
            while True:
                raw = await asyncio.wait_for(reader.readline(), 10.0)
                if not raw:
                    break
                if len(raw) > MAX_FRAME or not raw.endswith(b"\n"):
                    raise ValueError("Frame overflow")
                frame = json.loads(raw)
                if not isinstance(frame, dict):
                    raise ValueError("Object required")
                if frame.get("type") == "SESSION":
                    if node.session:
                        raise ValueError("Repeated SESSION")
                    session = frame.get("session")
                    if type(session) is not int or not 1 <= session <= 0xFFFFFFFF:
                        raise ValueError("Invalid session")
                    node.session = session
                elif frame.get("type") == "HELLO":
                    role = frame.get("board_id")
                    if not node.session or role not in (1, 2, 3) or node.board_id:
                        raise ValueError("Invalid HELLO")
                    node.board_id = role
                    previous = self.nodes.get(role)
                    self.nodes[role] = node
                    if previous is not None:
                        previous.writer.close()
                    worker = asyncio.create_task(self.monitor(node))
                elif "seq" in frame:
                    if frame.get("session") != node.session:
                        raise ValueError("Stale response session")
                    future = node.pending.get(frame["seq"])
                    if future is not None and not future.done():
                        future.set_result(frame)
                else:
                    logging.info("U%d event %s", node.board_id, frame)
        except (ValueError, OSError, asyncio.TimeoutError) as error:
            logging.warning("Connection ended: %s", error)
        finally:
            if worker is not None:
                worker.cancel()
                await asyncio.gather(worker, return_exceptions=True)
            if self.nodes.get(node.board_id) is node:
                del self.nodes[node.board_id]
            for future in node.pending.values():
                if not future.done():
                    future.cancel()
            writer.close()
            await writer.wait_closed()

    async def monitor(self, node):
        """Handshake then measure PING/READ_ALL; never interpret reads as continuity."""
        try:
            await node.request("HELLO")
            capabilities = await node.request("GET_CAPS")
            logging.info("U%d capabilities %s", node.board_id, capabilities)
            while self.nodes.get(node.board_id) is node:
                if self.scanning:
                    await asyncio.sleep(0.05)
                    continue
                response = await node.request("PING")
                if response.get("type") != "PONG":
                    raise ValueError("Expected PONG")
                # Scanning owns measurement timing; monitor only liveness.
                await asyncio.sleep(2)
        except (OSError, ValueError, asyncio.TimeoutError) as error:
            logging.error("U%d monitor failed: %s", node.board_id, error)
            node.writer.close()


class Discovery(asyncio.DatagramProtocol):
    """Reply only to bounded version-one nonce challenges on UDP/8766."""
    def __init__(self, port):
        self.port = port
        self.transport = None

    def connection_made(self, transport):
        """Retain the event-loop-owned UDP transport."""
        self.transport = transport

    def datagram_received(self, data, address):
        """Echo an eight-digit nonce and TCP port; no credential exchange."""
        try:
            fields = data.decode("ascii").split(" ")
            if len(fields) != 3 or fields[:2] != ["GRIDTEST_DISCOVER", "1"]:
                return
            if len(fields[2]) != 8 or any(c not in "0123456789abcdef" for c in fields[2]):
                return
            self.transport.sendto(f"GRIDTEST_OFFER 1 {fields[2]} {self.port}".encode(), address)
        except UnicodeDecodeError:
            return


async def scan_when_ready(coordinator, output):
    """Wait for nodes, then execute one scan and store deterministic report."""
    from matrix_scanner import Scanner, PERFBOARD, report
    import pathlib
    while set(coordinator.nodes) != {1, 2, 3}:
        await asyncio.sleep(0.1)
    await asyncio.sleep(1)
    coordinator.scanning = True
    try:
        rows, timing = await Scanner(coordinator.nodes).scan()
        result = report(PERFBOARD, rows)
        result["timing"] = timing
        pathlib.Path(output).write_text(json.dumps(result, indent=2), encoding="utf-8")
        logging.info("Scan report written to %s", output)
    except Exception:
        logging.exception("Scan aborted; no PASS result generated")
    finally:
        coordinator.scanning = False


async def run(host, port, scan_output=None):
    """Serve TCP indefinitely; discovery is not yet implemented by node firmware."""
    coordinator = Server()
    loop = asyncio.get_running_loop()
    udp, _ = await loop.create_datagram_endpoint(lambda: Discovery(port), local_addr=(host, 8766))
    try:
        server = await asyncio.start_server(coordinator.client, host, port, limit=MAX_FRAME+1)
        async with server:
            if scan_output:
                coordinator.scan_task = asyncio.create_task(scan_when_ready(coordinator, scan_output))
            await server.serve_forever()
    finally:
        if coordinator.scan_task is not None:
            coordinator.scan_task.cancel()
            await asyncio.gather(coordinator.scan_task, return_exceptions=True)
        udp.close()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--scan-output", help="Run one physical scan after all nodes handshake")
    arguments = parser.parse_args()
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    asyncio.run(run(arguments.host, arguments.port, arguments.scan_output))
