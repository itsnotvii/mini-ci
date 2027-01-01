# mini-ci

A small continuous integration system built from scratch, including its own container runtime in C++.

Push to GitHub, and mini-ci tests that exact commit in isolated containers, then puts a green check or a red X on it. It tests itself: every push compiles the container runtime inside a container made by that same runtime.

<!-- Add your demo video or a screenshot of a red X and a green check here -->

## How it works

```mermaid
flowchart LR
    You -- git push --> GitHub
    GitHub -- signed webhook --> Server[Server<br/>FastAPI]
    Server -- saves job --> Queue[(Job queue<br/>PostgreSQL)]
    Queue -- takes job --> Worker[Worker and runner<br/>Python]
    Worker -- saves log --> Queue
    Worker -- each step --> Mini[mini<br/>C++ runtime]
    Mini -- creates --> Container[Container<br/>Alpine Linux]
    Container -- exit code --> Mini
    Mini -- exit code --> Worker
    Worker -- check or X --> GitHub
```

| File | Purpose |
|---|---|
| `main.cpp` | `mini`, the container runtime: runs one command in isolation and returns its exit code |
| `runner.py` | Clones a repo at a commit and runs each step in `ci.toml` in a fresh container |
| `worker.py` | Takes jobs from the queue, saves logs and reports results to GitHub |
| `server.py` | Verifies GitHub webhooks and queues jobs |
| `schema.sql` | The jobs table |
| `bench.py` | Compares startup time with Docker |

## The container runtime

`mini` doesn't use Docker or any container library. It calls the Linux kernel directly.

| Feature | Used for |
|---|---|
| UTS, PID and mount namespaces | Private hostname, process list and mounts |
| `pivot_root` | Replacing the host's filesystem with Alpine Linux |
| OverlayFS on tmpfs | A clean disk for every run, with nothing to clean up afterwards |
| cgroups v2 | Limits of 512 MB of memory, half a CPU core and 64 processes |
| Bind mount (`-w`) | Sharing one workspace folder between steps |

```console
$ sudo ./mini ps
PID   USER     TIME  COMMAND
    1 root      0:00 ps
```

## Startup time

Time to start a container, run `true` and exit. Median of 30 runs on the same VM.

| Runtime | Median |
|---|---|
| mini | 2.2 ms |
| Docker (`--network none`) | 110.4 ms |

This isn't a like-for-like race. Docker does much more on each start, including security profiles, network isolation and talking to its daemon.

## Design decisions

- **Exit codes connect everything.** The runner never needs to understand a test, only whether it returned 0.
- **PostgreSQL is the queue.** `FOR UPDATE SKIP LOCKED` lets several workers take jobs without ever taking the same one, and jobs survive a crash.
- **Webhooks are signed.** The server checks an HMAC signature, so only GitHub can start a build.
- **Only the child changes its root filesystem.** An early version moved the parent process into Alpine too, which left it unable to delete its own cgroup.

## Limitations

- **Only run code you trust.** Containers share the host's network, and root inside is root on the host. User and network namespaces are the next step.
- A build that is killed for taking too long leaves its temporary folder behind.
- The path to the Alpine filesystem is hard-coded.

## Configuration

Steps run in order, and the first failure stops the build:

```toml
[[steps]]
name = "Compile mini"
run = "g++ -Wall -Wextra -Werror -o mini main.cpp"
```

## Running it

You need Linux with cgroups v2, an Alpine root filesystem in `/home/ubuntu/rootfs`, PostgreSQL, and the GitHub CLI, signed in.

```bash
sudo apt install -y build-essential postgresql python3-fastapi python3-uvicorn python3-psycopg gh
g++ -Wall -Wextra -o mini main.cpp

sudo -u postgres createuser $USER
sudo -u postgres createdb --owner $USER minici
psql minici -f schema.sql

WEBHOOK_SECRET=your-secret python3 -m uvicorn server:app --port 8000
python3 worker.py
```

To run a build by hand:

```bash
sudo python3 runner.py https://github.com/itsnotvii/mini-ci
```
