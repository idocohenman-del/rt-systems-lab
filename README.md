# Real-Time Systems Lab (C++17, Linux)

![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white) ![Linux](https://img.shields.io/badge/platform-Linux-FCC624?logo=linux&logoColor=black) ![CMake](https://img.shields.io/badge/build-CMake-064F8C?logo=cmake&logoColor=white) ![Tests](https://img.shields.io/badge/tests-19%20passing-brightgreen) ![License: MIT](https://img.shields.io/badge/license-MIT-blue)

![Real output of the four demos: periodic task latencies, pipe IPC, TCP round trips and pub-sub](docs/rtlab.png)

A hands-on study project in **real-time and embedded-style software** in modern C++. It has periodic prioritised threads, inter-process communication, framed TCP/IP telemetry, and a DDS-inspired publish-subscribe bus, with unit tests for each part.

It was built to learn the programming model used in mission computers and avionics software. It runs on standard Linux, not on a certified RTOS. See [docs/rtos-notes.md](docs/rtos-notes.md) for how the two differ.

| Module | What it shows |
|---|---|
| `PeriodicTask` | POSIX threads with **SCHED_FIFO** priorities, driven by `clock_nanosleep` on **absolute** deadlines; latency, jitter and deadline-miss statistics (min/avg/p99/max) |
| `Pipe` | **IPC** between a producer process and a consumer process (`fork` + POSIX pipe, atomic fixed-size records) |
| `TcpServer` / `TcpClient` / telemetry | **TCP/IP** sockets with a binary frame protocol: fixed header, length field, **network byte order**, ACKs, round-trip timing |
| `TopicBus` | **DDS-inspired** typed topics, publishers and subscribers, **KEEP_LAST history QoS**, late-joiner history |
| docs | **UML** class diagram ([docs/uml.md](docs/uml.md)), RTOS / VxWorks / INTEGRITY / BSP notes |
| tests | **19 unit tests**, run with `ctest` |

New to the code? Start with **[LEARN.md](LEARN.md)**, a guided walk-through of every part.

## Architecture

```mermaid
classDiagram
    direction LR
    PeriodicTask *-- TaskConfig
    PeriodicTask *-- LatencyStats
    TcpServer *-- Socket
    TcpClient ..> Socket : creates
    Socket ..> FrameHeader : frames
    FrameHeader .. SensorReading : payload
    Pipe ..> IpcSample
    TopicBus o-- Topic
    Topic o-- Subscriber
    Publisher --> Topic
    Topic *-- QoS
```

The full diagram, with fields and methods, is in [docs/uml.md](docs/uml.md). Module responsibilities and data flow are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Build, run, test

Requirements: a Linux machine with g++ (C++17) and CMake 3.16 or later. There are no other dependencies.

```bash
cmake -S . -B build
cmake --build build -j

# unit tests
cd build && ctest --output-on-failure && cd ..

# demos
./build/rt_tasks 2            # periodic tasks for 2 seconds (use sudo for SCHED_FIFO)
./build/ipc_demo 1000         # 1000 samples producer -> consumer
./build/tcp_server 5555 &     # start the server...
./build/tcp_client 5555 500   # ...and send it 500 telemetry frames
./build/pubsub_demo
```

`SCHED_FIFO` needs root or the `CAP_SYS_NICE` capability. Without it, `rt_tasks` falls back to normal scheduling and prints a note:

```bash
sudo ./build/rt_tasks 2
# or, without full sudo each time:
sudo setcap cap_sys_nice,cap_ipc_lock+ep ./build/rt_tasks
```

## Sample output

These are real runs on a 2-core Linux VM (kernel 6.18, not PREEMPT_RT).

### Periodic tasks (`rt_tasks 2`, with real-time priorities)

```
Scheduling: SCHED_FIFO (real-time priorities active)
Memory lock (mlockall): yes

Wake-up latency in microseconds (how late each task woke vs. its release time)
task              period prio     min     avg     p99      max   jitter  misses
sensor_1kHz       1000us   80    14.3    76.4   615.8   2755.6   2741.2  12/2000
control_200Hz     5000us   60    39.2   118.5   878.3   1501.8   1462.6   0/400
telemetry_50Hz   20000us   40    23.4    56.9   151.2    166.3    142.9   0/100
```

Without privileges, the fallback path:

```
Scheduling: SCHED_OTHER fallback - SCHED_FIFO not permitted (run as root or grant CAP_SYS_NICE for real-time priorities)
Memory lock (mlockall): yes

Wake-up latency in microseconds (how late each task woke vs. its release time)
task              period prio     min     avg     p99      max   jitter  misses
sensor_1kHz       1000us   80    46.8   157.7  1452.8   5185.7   5138.9  16/1000
control_200Hz     5000us   60    77.4   194.0  1152.9   3231.0   3153.6   0/200
telemetry_50Hz   20000us   40    70.5   126.7   936.4    936.4    866.0   0/50
```

**What the numbers show:** typical wake-up latency is tens of microseconds, but the **max** column reaches milliseconds. A normal Linux kernel in a shared VM gives no worst-case guarantee, and that is the reason avionics uses an RTOS (VxWorks, INTEGRITY) or a PREEMPT_RT kernel. The SCHED_FIFO run shows lower p99 latency than the fallback for the high-rate task. Numbers vary between runs.

### IPC (`ipc_demo 1000`)

```
IPC over POSIX pipe: producer pid 720 -> consumer pid 718
received 1000/1000 samples, out-of-order: 0, producer exit code: 0
transfer latency us: min 14.1  avg 47.6  p99 145.1  max 1605.0
```

### TCP/IP telemetry (`tcp_server` + `tcp_client 5555 500`)

```
[client] sent 500 frames, 500 acknowledged
[client] round-trip us: min 28.1  avg 36.0  p99 75.1  max 131.8
```
```
[server] listening on 127.0.0.1:5555
[server] client connected
[server] seq=0 sensor=7 value=21.500 status=0
[server] seq=1 sensor=7 value=21.525 status=0
[server] seq=2 sensor=7 value=21.550 status=0
[server] seq=100 sensor=7 value=21.021 status=0
[server] seq=200 sensor=7 value=21.228 status=0
[server] seq=300 sensor=7 value=21.825 status=0
[server] seq=400 sensor=7 value=21.956 status=0
[server] client disconnected: 500 frames ok, 0 rejected
```

### DDS-inspired pub-sub (`pubsub_demo`)

```
published 10 samples on topic 'nav/position'
display (callback, depth 5) received 10 samples
logger (poll, depth 3) kept 3 samples: #8 #9 #10
late joiner got 5 historical samples: #6 #7 #8 #9 #10
type check: topic 'nav/position' already exists with a different type
```

### Unit tests (`unit_tests`)

```
[ PASS ] stats_min_avg_max
[ PASS ] stats_percentile_nearest_rank
[ PASS ] stats_counts_misses_and_handles_empty
[ PASS ] timespec_add_carries_into_seconds
[ PASS ] timespec_diff_in_microseconds
[ PASS ] periodic_task_runs_every_iteration
[ PASS ] periodic_task_keeps_its_rhythm
[ PASS ] periodic_task_detects_deadline_miss
[ PASS ] header_roundtrip
[ PASS ] header_is_big_endian_on_the_wire
[ PASS ] header_rejects_bad_magic
[ PASS ] reading_roundtrip_with_negative_value
[ PASS ] tcp_frames_and_acks_over_loopback
[ PASS ] tcp_reassembles_split_frames
[ PASS ] pipe_between_processes
[ PASS ] pubsub_delivers_to_all_subscribers
[ PASS ] pubsub_history_depth_keeps_last_n
[ PASS ] pubsub_late_joiner_gets_history
[ PASS ] pubsub_rejects_wrong_type
19 tests, 0 failed
```

## Project layout

```
include/rtlab/   class headers
src/             implementations
apps/            rt_tasks, ipc_demo, tcp_server, tcp_client, pubsub_demo
tests/           mini_test.hpp (tiny framework) + test_all.cpp
docs/            uml.md, rtos-notes.md
LEARN.md         guided walk-through
```

## Honest scope

- The pub-sub bus is **DDS-inspired**, not a DDS implementation: it has no network discovery and no RTPS.
- The project runs on Linux, not on VxWorks or INTEGRITY, and has no BSP work. Those are covered as study notes in `docs/rtos-notes.md`.
- Tests use a small self-written, GoogleTest-style framework, so the project builds with no external dependencies.

## License

MIT, see [LICENSE](LICENSE).

## Author

**Ido Cohen**, B.Sc. Computer Science, College of Law and Business (CLB)
[GitHub](https://github.com/idocohenman-del) · [LinkedIn](https://linkedin.com/in/ido-cohen220)
