import subprocess
import time
from pathlib import Path

import psycopg

DB = "dbname=minici"
RUNNER = Path(__file__).resolve().parent / "runner.py"
TIME_LIMIT = "600"  # seconds


def claim_job(db):
    """Take the oldest queued job, or return None if there isn't one."""
    return db.execute(
        """
        UPDATE jobs SET status = 'running'
        WHERE id = (
            SELECT id FROM jobs WHERE status = 'queued'
            ORDER BY id LIMIT 1
            FOR UPDATE SKIP LOCKED
        )
        RETURNING id, repo, commit_sha
        """
    ).fetchone()


def run(repo, commit):
    """Run one build. Return its status and its full output."""
    result = subprocess.run(
        ["sudo", "timeout", "--signal=KILL", TIME_LIMIT,
         "python3", RUNNER, repo, commit],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        errors="replace",
    )
    status = "passed" if result.returncode == 0 else "failed"
    return status, result.stdout.replace("\x00", "")

def set_status(repo, commit, state, text):
    """Show a check mark, X or yellow dot on the commit."""
    name = repo.removeprefix("https://github.com/").removesuffix(".git")
    result = subprocess.run(
        ["gh", "api", f"repos/{name}/statuses/{commit}", "--silent",
         "-f", f"state={state}",
         "-f", "context=mini-ci",
         "-f", f"description={text}"]
    )
    if result.returncode != 0:
        print("could not update GitHub", flush=True)


def main():
    with psycopg.connect(DB, autocommit=True) as db:
        # If the worker died mid-build last time, run that job again
        db.execute("UPDATE jobs SET status = 'queued' WHERE status = 'running'")
        print("worker ready", flush=True)

        while True:
            job = claim_job(db)
            if job is None:
                time.sleep(2)
                continue

            job_id, repo, commit = job
            print(f"job {job_id}: running {commit[:7]}", flush=True)
            set_status(repo, commit, "pending", "build Running")
            status, log = run(repo, commit)
            db.execute(
                "UPDATE jobs SET status = %s, log = %s, finished_at = now() "
                "WHERE id = %s",
                (status, log, job_id),
            )
            state = "success" if status == "passed" else "failure"
            set_status(repo, commit, state, f"build {status}")
            print(f"job {job_id}: {status}", flush=True)


if __name__ == "__main__":
    main()