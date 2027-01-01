"""Compare container startup time: mini vs. Docker. Run with sudo."""
import statistics
import subprocess
import time
from pathlib import Path

MINI = Path(__file__).resolve().parent / "mini"
RUNS = 30

COMMANDS = {
    "mini": [MINI, "true"],
    "docker": ["docker", "run", "--rm", "--network", "none", "alpine", "true"],
}


def time_once(command):
    start = time.perf_counter()
    subprocess.run(command, check=True)
    return (time.perf_counter() - start) * 1000


def main():
    for name, command in COMMANDS.items():
        time_once(command)  # warm up, not counted
        times = [time_once(command) for _ in range(RUNS)]
        print(
            f"{name:8} median {statistics.median(times):7.1f} ms   "
            f"min {min(times):7.1f}   max {max(times):7.1f}   ({RUNS} runs)"
        )


if __name__ == "__main__":
    main()
