"""Expected-netlist analysis for explicit simulated or measured LOW-stimulus scans.

A pull-up-only READ_ALL is NOT a stimulus scan. Missing validity yields
INDETERMINATE, never a fabricated open/short/floating diagnosis.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class ScanRow:
    """One driven-channel observation; masks use channel 1 at bit zero."""
    driver: int
    low: int
    valid: int


def bit(channel):
    """Encode global channel 1..64, rejecting bool and invalid channel numbers."""
    if type(channel) is not int or not 1 <= channel <= 64:
        raise ValueError("channel must be integer 1..64")
    return 1 << (channel - 1)


def analyze(nets, rows):
    """Compare fully specified expected nets with valid LOW-stimulus rows.

    Returns opens, shorts and indeterminate observations. Electrically floating
    nets require additional measurements; no such diagnosis is inferred here.
    Duplicate/missing rows and missing channel coverage remain indeterminate.
    """
    expected = {}
    for net in nets:
        if not net:
            raise ValueError("empty net")
        mask = 0
        for channel in net:
            mask |= bit(channel)
        for channel in net:
            if channel in expected:
                raise ValueError("channel appears in multiple nets")
            expected[channel] = mask
    observed = {}
    for row in rows:
        bit(row.driver)
        if row.driver in observed or row.low < 0 or row.valid < 0:
            raise ValueError("duplicate row or negative mask")
        if row.low >= 1 << 64 or row.valid >= 1 << 64 or row.low & ~row.valid:
            raise ValueError("invalid mask")
        observed[row.driver] = row
    result = {"opens": [], "shorts": [], "indeterminate": [], "floating": "NOT_ESTABLISHED"}
    all_expected = sum(bit(channel) for channel in expected)
    for channel, wanted in sorted(expected.items()):
        row = observed.get(channel)
        if row is None:
            result["indeterminate"].append({"driver": channel, "reason": "missing stimulus row"})
            continue
        unknown = all_expected & ~row.valid
        if unknown:
            result["indeterminate"].append({"driver": channel, "unknown": f"{unknown:016x}"})
        if not row.valid & bit(channel) or not row.low & bit(channel):
            result["indeterminate"].append({"driver": channel, "reason": "driver not observed LOW"})
            continue
        opened = wanted & row.valid & ~row.low
        shorted = row.low & all_expected & ~wanted
        if opened:
            result["opens"].append({"driver": channel, "mask": f"{opened:016x}"})
        if shorted:
            result["shorts"].append({"driver": channel, "mask": f"{shorted:016x}"})
    return result


def simulate(nets, opens=(), bridges=()):
    """Generate idealized 64-channel rows with explicit broken contacts and bridges.

    This is a digital connectivity model, not an analog floating-net simulator.
    """
    adjacency = {channel: set() for channel in range(1, 65)}
    disconnected = set(opens)
    for channel in disconnected:
        bit(channel)
    for net in nets:
        for channel in net:
            bit(channel)
            if channel not in disconnected:
                adjacency[channel].update(set(net) - disconnected - {channel})
    for left, right in bridges:
        bit(left)
        bit(right)
        adjacency[left].add(right)
        adjacency[right].add(left)
    rows = []
    for driver in range(1, 65):
        reachable = {driver}
        pending = [driver]
        while pending:
            for channel in adjacency[pending.pop()] - reachable:
                reachable.add(channel)
                pending.append(channel)
        rows.append(ScanRow(driver, sum(bit(channel) for channel in reachable), (1 << 64) - 1))
    return rows
