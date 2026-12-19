"""Run exact-fixture simulated scan and emit evidence-labelled JSON report."""
import argparse
import asyncio
import json
from matrix_scanner import Scanner, PERFBOARD, report, simulation_nodes


async def main():
    """Select explicit digital fault injection; never claim instrument timing."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--open-net", choices=sorted(PERFBOARD))
    parser.add_argument("--bridge", nargs=2, type=int, metavar=("PIN_A", "PIN_B"))
    parser.add_argument("--stuck-low", type=int)
    args = parser.parse_args()
    opens = (PERFBOARD[args.open_net][0],) if args.open_net else ()
    bridges = (tuple(args.bridge),) if args.bridge else ()
    if args.stuck_low is not None and not 1 <= args.stuck_low <= 64:
        parser.error("--stuck-low must be 1..64")
    nodes = simulation_nodes(opens=opens, bridges=bridges,
                             stuck_low=(1 << (args.stuck_low-1)) if args.stuck_low else 0)
    try:
        rows, timing = await Scanner(nodes, settle_s=0).scan()
        result = report(PERFBOARD, rows)
        result.update(mode="SIMULATION", timing=timing)
    except RuntimeError as error:
        result = {"mode": "SIMULATION", "status": "ABORT", "error": str(error)}
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    asyncio.run(main())
