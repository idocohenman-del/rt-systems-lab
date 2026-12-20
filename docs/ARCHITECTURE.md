# Architecture

The project is a small library (`include/rtlab/` + `src/`) used by five demo programs (`apps/`) and one test binary (`tests/`). Each module is independent, so you can read and run them one at a time.

## Module responsibilities

| Module | Files | Responsibility |
|---|---|---|
| Latency statistics | `latency_stats.hpp/.cpp` | Collects wake-up latency samples (µs) for one task and reports min / avg / p99 / max, jitter and deadline misses. |
| Periodic tasks | `periodic_task.hpp/.cpp` | A POSIX thread that wakes on an **absolute** release time with `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)`, runs one job per period and records how late it woke. Tries `SCHED_FIFO` at the configured priority and falls back to normal scheduling when not permitted. |
| IPC | `ipc_pipe.hpp/.cpp` | RAII wrapper around a POSIX pipe for passing fixed-size `IpcSample` records between a producer and a consumer **process** after `fork()`. Records stay under `PIPE_BUF`, so each write is atomic. |
| Telemetry frames | `telemetry.hpp/.cpp` | A binary message format: fixed 16-byte header (magic, version, type, sequence, length) in network byte order, followed by a payload such as a `SensorReading`. Encodes, decodes and validates frames. |
| TCP/IP | `tcp.hpp/.cpp` | RAII `Socket`, `TcpServer` and `TcpClient` over BSD sockets. `read_exact()` collects exactly N bytes, because TCP is a byte stream and a frame can arrive in pieces. |
| Publish-subscribe | `topic_bus.hpp` (header-only) | A DDS-inspired, in-process bus: typed `Topic<T>`, `Publisher<T>`, `Subscriber<T>`, KEEP_LAST history depth, and history replay for late-joining subscribers. |

## Demo programs

| Program | Uses | What it shows |
|---|---|---|
| `rt_tasks` | Periodic tasks, latency stats | Three tasks at 1 kHz, 200 Hz and 50 Hz with rate-monotonic priorities, then a latency / jitter / deadline-miss table. |
| `ipc_demo` | IPC | A producer process sends N samples through a pipe; the consumer checks count, order and transfer latency. |
| `tcp_server` / `tcp_client` | TCP/IP, telemetry frames | The client streams sensor frames; the server validates each one and sends an ACK; the client measures round-trip time. |
| `pubsub_demo` | Publish-subscribe | One publisher, a callback subscriber, a polling subscriber with a smaller history, a late joiner, and a type-mismatch check. |

## Data flow

```mermaid
flowchart LR
    subgraph RT["rt_tasks (one process)"]
        T1["PeriodicTask 1 kHz<br/>prio 80"] --> S1[LatencyStats]
        T2["PeriodicTask 200 Hz<br/>prio 60"] --> S2[LatencyStats]
        T3["PeriodicTask 50 Hz<br/>prio 40"] --> S3[LatencyStats]
    end

    subgraph IPC["ipc_demo (two processes)"]
        P[Producer] -- "IpcSample records<br/>(POSIX pipe)" --> C[Consumer]
    end

    subgraph NET["tcp_client → tcp_server"]
        CL[Client] -- "telemetry frame<br/>header + SensorReading" --> SV[Server]
        SV -- "ACK frame" --> CL
    end

    subgraph PS["pubsub_demo (one process)"]
        PUB["Publisher&lt;Position&gt;"] --> TOP["Topic 'nav/position'<br/>KEEP_LAST N"]
        TOP --> SUB1[Callback subscriber]
        TOP --> SUB2[Polling subscriber]
        TOP --> SUB3[Late joiner]
    end
```

## Design choices

- **Absolute-time scheduling** keeps a fixed rhythm: the time spent working never adds up into drift.
- **RAII everywhere** (sockets, pipes, threads) so file descriptors and threads are always released, even on errors.
- **Network byte order and a magic number** in every frame, so sender and receiver agree on the bytes and the receiver can detect garbage.
- **Fixed 256 KiB thread stacks** keep memory locking (`mlockall`) workable under a normal user's limits.
- **Graceful fallback** when real-time scheduling or memory locking is not permitted, with a clear message instead of a crash.

See [uml.md](uml.md) for the class diagram and [rtos-notes.md](rtos-notes.md) for how this Linux project compares to a real RTOS.
