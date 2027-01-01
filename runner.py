import subprocess
import sys
import tempfile
import time
import tomllib
from pathlib import Path

MINI = Path(__file__).resolve().parent / "mini"


def run_step(step, workspace):
    """Run one step in a fresh container. Return True if it passed."""
    print(f"\n--- {step['name']}", flush=True)
    start = time.monotonic()
    result = subprocess.run([MINI, "-w", workspace, "sh", "-c", step["run"]])
    seconds = time.monotonic() - start

    passed = result.returncode == 0
    word = "PASS" if passed else f"FAIL (code {result.returncode})"
    print(f"{word} in {seconds:.2f}s", flush=True)
    return passed


def run_job(repo, commit=None):
    """Download a repo and run the steps in its ci.toml."""
    with tempfile.TemporaryDirectory(prefix="mini-ci-") as workspace:
        subprocess.run(["git", "clone", "--quiet", repo, workspace], check=True)
        if commit:
            subprocess.run(
                ["git", "-C", workspace, "checkout", "--quiet", commit], check=True
            )

        
        config = tomllib.loads((Path(workspace) / "ci.toml").read_text())

        for step in config["steps"]:
            if not run_step(step, workspace):
                return False  # stop at the first failure
        return True


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit("usage: sudo python3 runner.py <repo url> [commit]")
    ok = run_job(*sys.argv[1:])
    print("\nBUILD PASSED" if ok else "\nBUILD FAILED")
    sys.exit(0 if ok else 1)