# LEARN.md: a guided tour of the project

Read this with the code open next to it. Each part covers what it does, why it matters for real-time and embedded work, the lines worth understanding, and what to say about it in an interview.

The suggested reading order follows the sections below. The whole codebase is about 1,400 lines, so it's an afternoon of reading.

---

## 0. The layout

```
include/rtlab/   headers: the "what" (class interfaces)
src/             .cpp files: the "how" (implementations)
apps/            five small programs, one per topic
tests/           unit tests + a tiny test framework
docs/            UML diagram and RTOS study notes
CMakeLists.txt   build script
```

The classes live in a library (`rtlab`), and every program links against it. Reusable code stays separate from the demos, the way a real project is organised.

---

## 1. Periodic real-time tasks: `periodic_task.hpp/.cpp`, `apps/rt_tasks.cpp`

**What:** three POSIX threads (`pthread`) run at 1 kHz, 200 Hz and 50 Hz. Each has its own priority. Every cycle they record how late they woke up and whether they finished before the deadline.

**Why:** this is the basic pattern of mission computers. Fixed-rate loops read sensors, run control laws and send data, all at guaranteed rates.

**Key lines:**

```cpp
pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
pthread_attr_setschedpolicy(&attr, SCHED_FIFO);
param.sched_priority = cfg_.priority;
```

`SCHED_FIFO` is Linux's real-time policy. The highest-priority ready thread always runs, and it keeps running until it blocks. Without `EXPLICIT_SCHED` the thread would silently inherit the parent's normal policy. If the OS refuses (you need root or `CAP_SYS_NICE`), `pthread_create` returns `EPERM` and we fall back to normal scheduling and say so.

```cpp
clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next_release, nullptr);
...
timespec_add_us(next_release, cfg_.period_us);
```

This is the most important idea in the project. We sleep until an **absolute** time. If we wrote `sleep(1 ms)` after a job that took 0.3 ms, each cycle would take 1.3 ms and the schedule would drift. With absolute times the release points stay at 0, 1, 2, 3 ms… no matter how long the job took. The `periodic_task_keeps_its_rhythm` test proves it.

`CLOCK_MONOTONIC` never jumps backwards. Wall-clock time can (NTP corrections, daylight saving), which would break the timing.

**Measuring:**

- latency = when we woke − when we should have woken
- jitter = max latency − min latency
- deadline miss = the job finished after `release + deadline`

`LatencyStats` reports min, avg, **p99** and **max**. In real-time work the worst case matters more than the average.

**Extras in `rt_tasks.cpp`:**

- `mlockall()` locks memory into RAM so a page fault can't stall a task.
- Each thread gets a fixed 256 KiB stack, so memory is sized up front.
- Priorities follow the **rate-monotonic** rule: shorter period, higher priority.

**Say in an interview:** *"I wrote periodic pthreads with SCHED_FIFO priorities, timed with clock_nanosleep on absolute monotonic deadlines so they don't drift. I measured wake-up latency, jitter and deadline misses, and looked at p99 and max rather than averages. On standard Linux the max is noticeably higher than the average, which is exactly why avionics uses a real RTOS or PREEMPT_RT."*

---

## 2. IPC between processes: `ipc_pipe.hpp/.cpp`, `apps/ipc_demo.cpp`

**What:** `fork()` makes two processes. The child is the producer and writes sensor samples into a POSIX pipe. The parent is the consumer: it reads them, checks their order, and measures transfer latency.

**Why:** real systems are split into processes (or RTOS partitions) so a crash in one doesn't take down the others, and IPC is how they talk.

**Key ideas:**

- After `fork()`, each side closes the end it doesn't use (`use_as_reader` / `use_as_writer`). The reader only sees end-of-data once every write end is closed. Forget this and the reader hangs forever, which is a classic bug.
- `static_assert(sizeof(IpcSample) <= PIPE_BUF)`: writes of up to `PIPE_BUF` bytes are **atomic**, so a record is never split or mixed with another one. The check happens at compile time.
- Every system call retries on `EINTR` (interrupted by a signal). Robust code always handles this.

**Alternatives to know:** POSIX message queues (`mq_open`, with priorities per message), shared memory with a semaphore (fastest, but you need to sync), and Unix domain sockets. On VxWorks the equivalent is `msgQSend` / `msgQReceive`.

---

## 3. TCP/IP telemetry: `telemetry.hpp/.cpp`, `tcp.hpp/.cpp`, `apps/tcp_server.cpp`, `apps/tcp_client.cpp`

**What:** a client sends "sensor telemetry" frames over TCP on localhost. The server parses each one and replies with an ACK that echoes the sequence number. The client measures the round-trip time.

**The frame format** (16-byte header + payload):

```
magic(2) version(1) type(1) sequence(4) timestamp_us(6) payload_len(2) | payload
```

**Why each field exists:**

- **magic:** if the stream ever gets out of sync, the receiver spots garbage straight away instead of misreading it.
- **version:** lets the protocol change later without breaking old receivers.
- **payload_len:** **TCP is a byte stream, not a message stream.** A 23-byte send may arrive as 5 + 18 bytes, so the receiver needs to know how many bytes make up one message. The `tcp_reassembles_split_frames` test sends one frame in three pieces to prove the code handles this.

**Network byte order:** numbers are sent big-endian (`htons`, `htonl`), so machines with different CPU byte orders agree on the meaning. There is no standard function for 48 bits, so `put48` writes it byte by byte. The value is sent as an integer in milli-units (`value_milli`) rather than as a float, which avoids float-format questions on the wire.

**RAII sockets:** `Socket` closes its file descriptor in its destructor and is move-only. Because of that, sockets can't leak or be closed twice.

**Two low-latency details:**

- `TCP_NODELAY` turns off Nagle's algorithm, so small frames go out immediately instead of waiting to be batched.
- `MSG_NOSIGNAL` means writing to a closed peer returns an error instead of killing the process with SIGPIPE.

**Say in an interview:** *"Because TCP is a stream, I framed messages with a fixed binary header and a length field, read exactly N bytes in a loop, encoded everything in network byte order, and validated a magic and version number. I tested it by deliberately splitting a frame across three sends."*

---

## 4. DDS-inspired publish-subscribe: `topic_bus.hpp`, `apps/pubsub_demo.cpp`

**Be honest about this one:** it is **not** DDS. It's a ~150-line in-process imitation built to understand DDS's main ideas.

**DDS ideas reproduced:**

- **Topics are named and typed.** `"nav/position"` always carries a `Position`, and `TopicBus` throws if you try to reuse the name with another type.
- **Publishers and subscribers are decoupled.** A publisher doesn't know who is listening. In avionics this lets you add a new display without changing the navigation code.
- **QoS history depth (KEEP_LAST N).** Each subscriber keeps only the newest N samples, so a slow reader never blocks a fast writer. In the demo the depth-3 logger keeps only samples 8, 9 and 10.
- **Late joiners get history.** A subscriber that joins late still receives the last N samples, similar to DDS `TRANSIENT_LOCAL` durability.

**What real DDS adds:** automatic discovery over the network, the RTPS wire protocol over UDP, many more QoS policies (reliability, deadline, liveliness, ownership), and code generated from IDL type definitions. Common implementations are RTI Connext, eProsima Fast DDS and Cyclone DDS. ROS 2 is built on DDS.

**C++ concepts used here:** templates (`Topic<T>`), `shared_ptr`, `std::function` callbacks, `std::mutex` with `lock_guard`, and type erasure with `std::type_index` plus `shared_ptr<void>`. One design detail is worth noticing: callbacks run **outside** the lock, so a callback that publishes again can't deadlock.

---

## 5. OOP and UML: `docs/uml.md`

The design uses:

- **Encapsulation:** private members such as `samples_` and `fd_`, with a public interface.
- **Composition:** `PeriodicTask` *has a* `LatencyStats`.
- **RAII:** `Socket` and `Pipe` own their resources.
- **Rule of five / non-copyable types:** threads and file descriptors must not be copied, so the copy constructors are `= delete`.
- **Generic programming:** the templates in the pub-sub bus.

The UML class diagram is written in Mermaid, and GitHub draws it automatically. In the job ad, "software modeling" usually means UML class, sequence and state diagrams.

---

## 6. Unit tests: `tests/`

GoogleTest wasn't available, so `mini_test.hpp` is a ~60-line framework with the same style (`TEST`, `CHECK`, `CHECK_NEAR`). It's wired into CMake's `ctest`. There are 19 tests covering every module, including:

- timing behaviour: no drift, deadline misses detected,
- byte-level correctness of the wire format (big-endian, bad magic rejected),
- a real TCP exchange over loopback, including split frames,
- a real two-process pipe exchange,
- every pub-sub QoS rule.

If you install GoogleTest later (`sudo apt install libgtest-dev`), porting is easy: `CHECK` becomes `EXPECT_TRUE` and `CHECK_NEAR` becomes `EXPECT_NEAR`.

---

## 7. Git: how to publish this yourself

This folder deliberately has **no git history**. Make the commits yourself, because the history is part of what people look at.

```bash
cd rt-systems-lab

# 1. Start a repository and tell Git who you are (one time only)
git init
git config user.name "Ido Cohen"
git config user.email "Idocohen220@gmail.com"

# 2. Keep build output out of the repo (.gitignore is already included)
cat .gitignore

# 3. Commit in logical steps. This tells a story and is good practice.
git add CMakeLists.txt include/rtlab/latency_stats.hpp src/latency_stats.cpp
git commit -m "Add latency statistics (min/avg/p99/max, deadline misses)"

git add include/rtlab/periodic_task.hpp src/periodic_task.cpp apps/rt_tasks.cpp
git commit -m "Add periodic SCHED_FIFO tasks with absolute-time scheduling"

git add include/rtlab/ipc_pipe.hpp src/ipc_pipe.cpp apps/ipc_demo.cpp
git commit -m "Add producer/consumer IPC over a POSIX pipe"

git add include/rtlab/telemetry.hpp src/telemetry.cpp include/rtlab/tcp.hpp src/tcp.cpp apps/tcp_*.cpp
git commit -m "Add framed TCP/IP telemetry client and server"

git add include/rtlab/topic_bus.hpp apps/pubsub_demo.cpp
git commit -m "Add DDS-inspired typed publish-subscribe bus with history QoS"

git add tests/
git commit -m "Add unit tests for all modules"

git add .
git commit -m "Add README, UML diagram, RTOS notes and learning guide"

# 4. On github.com: New repository -> name it rt-systems-lab -> Public ->
#    do NOT add a README (you already have one) -> Create.

# 5. Connect and push
git branch -M main
git remote add origin https://github.com/idocohenman-del/rt-systems-lab.git
git push -u origin main
```

GitHub will ask you to sign in. For HTTPS pushes it wants a **personal access token** rather than your password (Settings → Developer settings → Personal access tokens).

**Useful everyday commands:** `git status` shows what changed, `git diff` shows the exact changes, `git log --oneline` shows the history, `git checkout -b feature-x` makes a branch, and `git restore file` undoes uncommitted edits.

---

## 8. Ideas to extend it (great for learning and for interviews)

1. Add a `std::mutex` shared between two tasks and demonstrate **priority inversion**, then fix it with `PTHREAD_PRIO_INHERIT`.
2. Replace the pipe with a **POSIX message queue** (`mq_open`) and use its message priorities.
3. Pin each task to a CPU core with `pthread_setaffinity_np` and compare the jitter.
4. Send telemetry over **UDP** instead of TCP and handle lost packets with the sequence numbers.
5. Run on a PREEMPT_RT kernel (or a Raspberry Pi with one) and compare the `max` column.
