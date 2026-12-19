"""Execute actual portable firmware and Python model tests with recorded timing.

Requires a host C compiler plus CMake on PATH. Does not build ESP-IDF, flash,
measure physical latency, install dependencies or simulate passed results.
"""
import argparse
import json
import pathlib
import shutil
import subprocess
import sys
import time


def run_case(name, command, timeout):
    """Execute a bounded child process and return its real output/exit evidence."""
    started = time.monotonic_ns()
    try:
        completed = subprocess.run(command, capture_output=True, text=True, timeout=timeout,
                                   check=False)
        return {"name": name, "status": "PASS" if completed.returncode == 0 else "FAIL",
                "duration_ms": (time.monotonic_ns() - started) // 1_000_000,
                "exit_code": completed.returncode, "stdout": completed.stdout,
                "stderr": completed.stderr}
    except (OSError, subprocess.TimeoutExpired) as error:
        return {"name": name, "status": "BLOCKED", "error": str(error),
                "duration_ms": (time.monotonic_ns() - started) // 1_000_000}


def main():
    """Run independent Python tests even when the host C toolchain is missing."""
    root = pathlib.Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=pathlib.Path, default=root / "host-test-results.json")
    options = parser.parse_args()
    results = [run_case("digital_netlist", [sys.executable, "-m", "unittest", "discover",
                        "-s", str(root / "tools"), "-p", "test_*.py"], 30)]
    cmake = shutil.which("cmake")
    ctest = shutil.which("ctest")
    if cmake is None or ctest is None:
        results.append({"name": "portable_firmware", "status": "BLOCKED",
                        "error": "Host CMake/CTest not on PATH"})
    else:
        build = root / "build_host"
        phases = [
            ("host_configure", [cmake, "-S", str(root / "firmware/tests"), "-B", str(build)]),
            ("host_compile", [cmake, "--build", str(build)]),
            ("portable_firmware", [ctest, "--test-dir", str(build), "--output-on-failure"]),
        ]
        for name, command in phases:
            result = run_case(name, command, 120)
            results.append(result)
            if result["status"] != "PASS":
                break
    report = {"schema": 1, "hardware_measured": False, "results": results}
    options.output.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0 if all(item["status"] == "PASS" for item in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
