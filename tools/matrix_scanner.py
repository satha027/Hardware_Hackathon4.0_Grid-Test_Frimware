"""Physical 64-row scan orchestration and explicit simulation transport.

Only one coordinator may command a trusted-LAN system. Software leases are not
independent cutoffs; any uncertain release aborts all further activation.
"""
import asyncio
import itertools
import time
from matrix_map import MATRIX, describe
from scan_model import ScanRow, bit, simulate

FULL = (1 << 64) - 1
PERFBOARD = {"N1": [9, 59], "N2": [57, 14], "N3": [45, 64],
             "N4": [48, 4], "N5": [19, 27]}


def complete_nets(named):
    """Include every unused pad as a named singleton, so phantom bridges are visible."""
    result = {str(name): list(pins) for name, pins in named.items()}
    used = set()
    for pins in result.values():
        if not pins:
            raise ValueError("empty net")
        for pin in pins:
            bit(pin)
            if pin in used:
                raise ValueError("duplicate expected pin")
            used.add(pin)
    for pin in range(1, 65):
        if pin not in used:
            result[f"UNUSED_{pin:02d}"] = [pin]
    return result


def report(named, rows):
    """Analyze reciprocal directed evidence before union-find; never infer floating voltage."""
    expected = complete_nets(named)
    ownership = {pin: name for name, pins in expected.items() for pin in pins}
    indexed = {}
    for row in rows:
        bit(row.driver)
        if row.driver in indexed or type(row.low) is not int or type(row.valid) is not int:
            raise ValueError("duplicate/invalid row")
        if not 0 <= row.low <= FULL or not 0 <= row.valid <= FULL or row.low & ~row.valid:
            raise ValueError("invalid mask")
        indexed[row.driver] = row
    parent = list(range(65))
    def find(pin):
        """Path-compress a bounded 64-element forest."""
        while parent[pin] != pin:
            parent[pin] = parent[parent[pin]]
            pin = parent[pin]
        return pin
    findings = []
    for left, right in itertools.combinations(range(1, 65), 2):
        first, second = indexed.get(left), indexed.get(right)
        valid = (first is not None and second is not None and
                 first.valid & bit(right) and second.valid & bit(left) and
                 first.valid & bit(left) and second.valid & bit(right) and
                 first.low & bit(left) and second.low & bit(right))
        if not valid:
            findings.append(dict(kind="UNREACHABLE", pins=[describe(left), describe(right)]))
            continue
        forward, reverse = bool(first.low & bit(right)), bool(second.low & bit(left))
        if forward != reverse:
            findings.append(dict(kind="INDETERMINATE_ASYMMETRIC", pins=[describe(left), describe(right)]))
        elif forward:
            parent[find(right)] = find(left)
            if ownership[left] != ownership[right]:
                findings.append(dict(kind="SHORT", nets=sorted([ownership[left], ownership[right]]),
                                     pins=[describe(left), describe(right)]))
        elif ownership[left] == ownership[right]:
            findings.append(dict(kind="OPEN", nets=[ownership[left]], pins=[describe(left), describe(right)]))
    groups = {}
    for pin in range(1, 65):
        groups.setdefault(find(pin), []).append(pin)
    return {"findings": findings, "components": sorted(groups.values(), key=lambda pins: pins[0]),
            "floating": "NOT_ESTABLISHED_BY_DIGITAL_CONTINUITY", "rows": len(indexed)}


class Scanner:
    """Single scan owner with positive release barriers and fail-closed validity checks."""
    def __init__(self, nodes, settle_s=0.001):
        self.nodes = nodes
        self.lock = asyncio.Lock()
        self.settle_s = settle_s
        self.uncertain = False

    async def release(self):
        """Require all three release acknowledgments; timeout never proves release."""
        replies = await asyncio.gather(*(self.nodes[role].request("RELEASE_ALL", timeout=0.2)
                                         for role in (1, 2, 3)), return_exceptions=True)
        if any(not isinstance(reply, dict) or reply.get("released") is not True for reply in replies):
            self.uncertain = True
            raise RuntimeError("RELEASE_UNCERTAIN: no further drive permitted")

    async def sample(self):
        """Combine disjoint complete masks from parallel node reads."""
        replies = await asyncio.gather(*(self.nodes[role].request("READ_ALL", timeout=0.05)
                                         for role in (1, 2, 3)))
        levels = valid = 0
        for role, reply in zip((1, 2, 3), replies):
            expected = sum(bit(e["pin"]) for e in MATRIX if e["board_id"] == role)
            received = int(reply["valid"], 16)
            high = int(reply["levels"], 16)
            if received != expected or high & ~received or valid & received:
                raise RuntimeError("INVALID_OR_OVERLAPPING_SAMPLE")
            valid |= received
            levels |= high
        if valid != FULL:
            raise RuntimeError("INCOMPLETE_MATRIX")
        return levels

    async def scan(self):
        """Preflight then 64 sequential drives, bounded read rounds and release barriers."""
        async with self.lock:
            if self.uncertain or set(self.nodes) != {1, 2, 3}:
                raise RuntimeError("MISSING_NODE_OR_UNCERTAIN_RELEASE")
            identities = tuple(self.nodes[role] for role in (1, 2, 3))
            started = time.monotonic()
            rows = []
            try:
                await self.release()
                for _ in range(3):
                    await asyncio.sleep(self.settle_s)
                    if await self.sample() != FULL:
                        raise RuntimeError("STUCK_LOW_BASELINE: scan aborted before drive")
                for entry in MATRIX:
                    if tuple(self.nodes[role] for role in (1, 2, 3)) != identities:
                        raise RuntimeError("NODE_GENERATION_CHANGED")
                    lid = await self.nodes[1].request("PING", timeout=0.05)
                    if lid.get("lid_closed") is not True:
                        raise RuntimeError("LID_OPEN_OR_UNKNOWN")
                    owner = self.nodes[entry["board_id"]]
                    drive_start = time.monotonic()
                    ack = await owner.request("DRIVE_LOW", timeout=0.04, pin=entry["pin"])
                    if ack.get("type") != "ACK" or ack.get("active") != entry["pin"]:
                        raise RuntimeError("DRIVE_REJECTED")
                    await asyncio.sleep(self.settle_s)
                    levels = await self.sample()
                    status = await owner.request("PING", timeout=0.015)
                    if status.get("active") != entry["pin"] or time.monotonic()-drive_start >= 0.065:
                        raise RuntimeError("EXPIRED_OR_LATE_ROW")
                    low = FULL ^ levels
                    if not low & bit(entry["pin"]):
                        raise RuntimeError("DRIVER_NOT_LOW")
                    rows.append(ScanRow(entry["pin"], low, FULL))
                    await self.release()
                    await asyncio.sleep(self.settle_s)
                return rows, {"elapsed_s": time.monotonic()-started, "hardware_timing_measured": False}
            finally:
                cleanup = asyncio.create_task(self.release())
                try:
                    await asyncio.shield(cleanup)
                except asyncio.CancelledError:
                    await cleanup
                    raise


class SimNode:
    """Explicit idealized mock node sharing one global drive state; no GPIO operations."""
    def __init__(self, role, shared, rows, stuck_low=0):
        self.role, self.shared, self.rows, self.stuck_low = role, shared, rows, stuck_low

    async def request(self, command, timeout=1, **fields):
        """Model scanner commands; software lease is not exercised by this digital mock."""
        del timeout
        if command == "RELEASE_ALL":
            if self.shared.get("owner") == self.role:
                self.shared.clear()
            return {"released": True}
        if command == "DRIVE_LOW":
            pin = fields["pin"]
            if self.shared or describe(pin)["board_id"] != self.role:
                return {"type": "NACK"}
            self.shared.update(owner=self.role, pin=pin)
            return {"type": "ACK", "active": pin}
        if command == "PING":
            return {"active": self.shared.get("pin", 0) if self.shared.get("owner") == self.role else 0, "lid_closed": self.role == 1}
        if command == "READ_ALL":
            valid = sum(bit(e["pin"]) for e in MATRIX if e["board_id"] == self.role)
            driven = self.shared.get("pin")
            low = (self.rows[driven-1].low if driven else 0) | self.stuck_low
            return {"valid": f"{valid:016x}", "levels": f"{valid & ~low:016x}"}
        raise ValueError(command)


def simulation_nodes(nets=None, opens=(), bridges=(), stuck_low=0):
    """Construct three simulated peers for the exact physical ownership manifest."""
    shared = {}
    rows = simulate(list((nets or PERFBOARD).values()), opens, bridges)
    return {role: SimNode(role, shared, rows, stuck_low) for role in (1, 2, 3)}
