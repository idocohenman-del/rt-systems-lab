# RTOS study notes

Plain-English notes on real-time operating systems, written while building this lab.

## What "real-time" actually means

Real-time doesn't mean fast. It means **predictable**: every job finishes before its deadline, every time.

- **Hard real-time:** a missed deadline is a failure. Examples are flight control and airbag firing.
- **Firm real-time:** a late result is worthless, but nothing crashes. An example is a video frame that arrives too late.
- **Soft real-time:** a late result is worse, but still useful. An example is a UI update.

Engineers care about the **worst case**, not the average. A system that averages 50 µs but sometimes takes 5 ms isn't real-time if the deadline is 1 ms. That's why this lab prints `p99` and `max`, not just `avg`.

## Core concepts

| Concept | What it means | Where it shows up in this lab |
|---|---|---|
| Task / thread | One independent flow of work | each `PeriodicTask` is a pthread |
| Period | How often a task must run | `period_us` |
| Deadline | When the job must be finished | `deadline_us` (defaults to the period) |
| Release time | When the job becomes ready to run | `next_release` |
| Latency | How late the task actually started | `woke - next_release` |
| Jitter | How much that latency varies | `max - min` |
| Priority-based preemptive scheduling | The highest-priority ready task always runs and interrupts lower ones | `SCHED_FIFO` with priorities 80/60/40 |
| Rate-monotonic priority assignment | Shorter period means higher priority (provably optimal for fixed priorities) | 1 kHz → 80, 200 Hz → 60, 50 Hz → 40 |
| Priority inversion | A high-priority task waits on a lock held by a low-priority one while a medium task runs | not demonstrated; fixed with priority-inheritance mutexes |
| Determinism | Same inputs give the same timing | `mlockall`, fixed stacks, no allocation in the loop |

### Priority inversion (an interview favourite)

The Mars Pathfinder lander (1997) kept rebooting because of it. A low-priority task held a mutex, a high-priority task waited for it, and medium-priority tasks kept pre-empting the low one. The fix, enabled remotely, was **priority inheritance**: the lock holder temporarily inherits the waiter's priority. In POSIX that is `pthread_mutexattr_setprotocol(&attr, PTHREAD_PRIO_INHERIT)`.

## VxWorks

- A commercial RTOS from Wind River, used widely in aerospace and defence (avionics, Mars rovers, spacecraft).
- **Tasks** have priorities from 0 (highest) to 255, the opposite direction to Linux. Scheduling is priority-preemptive, with optional round-robin between equal priorities.
- Classic API: `taskSpawn()`, semaphores (`semBCreate`, `semMCreate` with priority inheritance), message queues (`msgQCreate`, `msgQSend`), and watchdog timers.
- Supports a **POSIX** interface too, so code like this lab's pthreads and `clock_nanosleep` ports over with modest changes.
- **VxWorks 653** is the ARINC 653 version for avionics. It splits the system into time and space **partitions**, so one application can't starve or corrupt another. That's what makes DO-178C certification practical.
- Code is cross-compiled on a host PC and runs on a target board. Debugging usually happens over a network or JTAG link.

## INTEGRITY (Green Hills)

- A commercial RTOS built around a separation **microkernel**: the kernel is tiny and everything else runs in protected **address spaces**.
- It guarantees resources (memory, CPU time windows) to each partition, so a fault stays inside its partition.
- **INTEGRITY-178B / 178 tuMP** is certified for avionics (DO-178B/C Level A) and for high-security use.
- It offers its own API and a POSIX layer.

## What a BSP is

A **Board Support Package** is the layer of code that makes an OS run on one specific circuit board. It typically includes:

- boot code that initialises the CPU, clocks and memory controller,
- interrupt controller setup and the system timer that drives the scheduler's tick,
- drivers for the board's devices (Ethernet, serial ports, discrete I/O, ARINC 429 / MIL-STD-1553 cards in avionics),
- the memory map: which addresses are RAM, flash and device registers.

The same VxWorks kernel runs on many boards. The BSP is what changes. "Experience with a BSP" means you have brought up, configured or debugged this layer on real hardware.

## How this Linux lab differs from a true RTOS

| | This lab (standard Linux) | A true RTOS (VxWorks, INTEGRITY) |
|---|---|---|
| Worst-case latency | Not guaranteed. The kernel, other processes and the VM can delay a task (see the `max` column) | Bounded and documented |
| Kernel preemption | Partial. PREEMPT_RT patches make Linux much closer to an RTOS | Fully preemptive and designed for it |
| Partitioning | Process isolation only | Time and space partitioning (ARINC 653) |
| Certification | None | DO-178C artefacts available |
| Hardware | Runs on a PC or VM | Runs on the target board through its BSP |

Even so, the **programming model is the same**: prioritised threads, absolute-time periodic loops, IPC, careful memory use, and worst-case measurement. That is what this project practises.

## Further reading

- POSIX man pages: `sched(7)`, `pthread_attr_setschedpolicy(3)`, `clock_nanosleep(2)`, `mlockall(2)`, `pipe(7)`, `tcp(7)`
- *Real-Time Systems* by Jane W. S. Liu, the classic textbook on scheduling theory
- The OMG DDS specification, for the real version of the pub-sub ideas used in this lab
