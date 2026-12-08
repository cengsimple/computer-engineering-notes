# Concurrency vs. Parallelism in Systems and Application Code

When designing high-throughput servers, data pipelines, or responsive applications, engineers frequently conflate **concurrency** and **parallelism**. Together, they explain how software structures independent tasks so they can make progress over overlapping time windows while exploiting multiple CPU cores when available.

In this article, we will examine what concurrency and parallelism mean in execution terms, how they differ across single-core and multi-core hardware, how they look in concrete code examples, how runtime schedulers map tasks to OS threads, and what trade-offs each model introduces.

## What Is the Difference Between Concurrency and Parallelism?

Rather than being synonyms, **concurrency** is a property of *program structure* (dealing with multiple tasks making interleaved progress), whereas **parallelism** is a property of *hardware execution* (running multiple computations simultaneously at the exact same instant).

We can distinguish the two models across execution mechanics as follows:

- **Concurrency (Dealing with Many Things at Once):** Multiple tasks are in progress over the same time interval. On a single core, a scheduler interleaves tasks via context switching or cooperative yielding so progress continues while one task waits (for example, on network I/O).

- **Parallelism (Doing Many Things at Once):** Two or more tasks execute instructions simultaneously on separate CPU cores or hardware execution units. True parallelism requires multiple physical or logical cores executing concurrently at the same nanosecond.

- **Concurrent Without Parallel:** A single-core event loop or thread pool handles ten incoming HTTP connections by interleaving I/O waits and short CPU slices. Tasks overlap in lifetime, but never execute at the exact same instant.

- **Parallel Without Concurrent (Rare in Practice):** A single batch loop vectorizes or splits a monolithic array calculation across cores with a single logical goal—often described as data parallelism—though real-world systems routinely combine concurrency and parallelism.

> **Note:** Concurrency is an architectural and scheduling concern; parallelism is an execution concern. Well-structured concurrent code can run on one core *or* scale across many cores depending on the runtime and hardware.

## Execution Mechanics: Threads, Schedulers, and Cores

At the operating system and runtime level, concurrent tasks are scheduled onto execution contexts—typically **OS threads** (managed by the kernel scheduler) or **user-space tasks / goroutines / async tasks** (scheduled by a language runtime onto a pool of OS threads, often called an $M:N$ scheduler).

A typical multi-core runtime mapping looks like this:

| Concept | Primary Unit | Hardware Requirement | Typical Bottleneck |
| :--- | :--- | :--- | :--- |
| **Concurrency** | Task, coroutine, goroutine, or thread | 1 or more cores | Blocking I/O, lock contention, scheduling overhead |
| **Parallelism** | Kernel thread or worker on distinct core | 2 or more cores (or SIMD/GPU lanes) | Memory bandwidth, cache-line bouncing, synchronization |
| **I/O-Bound Workload** | Async task or worker thread | 1 core often suffices | Network latency, disk I/O, socket backpressure |
| **CPU-Bound Workload** | Parallel worker threads / processes | Multiple cores | Instruction throughput, Amdahl's law serial fraction |

You can inspect how threads and CPU cores are utilized on Linux during execution using standard observability tools:

```bash
ps -eLf | head -n 20
```

Each entry shows lightweight processes (threads) alongside process IDs (`PID`) and thread IDs (`LWP`), helping you verify whether work is actually spread across multiple threads or multiplexed on one.

![Concurrency vs parallelism](assets/concurrency-vs-parallelism.jpeg)

## Code Examples: Concurrency vs. Parallelism in Practice

Because code structure shapes how work is scheduled, comparing a **concurrent I/O-bound workflow** against a **parallel CPU-bound workflow** makes the distinction concrete.

### 1. Concurrent Work (Interleaved Tasks / Async or Thread Scheduling)

In a concurrent design, multiple tasks start and advance while waiting on slow operations or yielding control. Even on a single core, total wall-clock time drops dramatically compared to sequential blocking calls because waiting time overlaps:

```python
import asyncio
import time

async def fetchService(name: str, delay: float) -> str:
    # Simulates non-blocking network I/O where control yields to the event loop
    await asyncio.sleep(delay)
    return f"{name} ready after {delay:.1f}s"

async def main() -> None:
    start = time.perf_counter()

    # Tasks are structured concurrently within a single thread
    results = await asyncio.gather(
        fetchService("auth-service", 0.5),
        fetchService("billing-service", 0.5),
        fetchService("inventory-service", 0.5), 
    )

    elapsed = time.perf_counter() - start
    for item in results:
        print(item)
    print(f"Total elapsed time: {elapsed:.2f}s")

if __name__ == "__main__":
    asyncio.run(main())
```

Here, all three `fetch_service` coroutines are active concurrently. While one sleeps on simulated I/O, the event loop runs the others—finishing in roughly `0.5s` rather than `1.5s` on a single thread.

### 2. Parallel Work (Pinned Across Separate Cores)

Creating two OS threads does not by itself force them onto different cores—the kernel scheduler is free to interleave both on one core. On Linux, pinning each thread to a distinct logical core with `pthread_setaffinity_np` prevents the scheduler from placing them on the same core:

```c
#define _GNU_SOURCE
#include <pthread.h>
#include <sched.h>
#include <stdio.h>

typedef struct {
    long start;
    long end;
    long sum;
    int core_id;
} Range;

void *sum_range(void *arg) {
    Range *r = (Range *)arg;

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(r->core_id, &cpuset);
    pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);

    r->sum = 0;
    for (long i = r->start; i <= r->end; i++) {
        r->sum += i;
    }

    return NULL;
}

int main(void) {
    Range first  = {1, 50000000, 0, 0};
    Range second = {50000001, 100000000, 0, 1};

    pthread_t t1, t2;

    /* Pin each half to a separate logical CPU core */
    pthread_create(&t1, NULL, sum_range, &first);
    pthread_create(&t2, NULL, sum_range, &second);

    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("Total = %ld\n", first.sum + second.sum);
    return 0;
}
```

When compiled with `gcc -O2 -Wall -Wextra -pthread parallel_sum.c -o parallel_sum` on Linux with at least two cores (`0` and `1`), the two threads cannot share a core, and `main` adds `first.sum + second.sum` once both finish.

> **Note:** CPU affinity guarantees that the two threads never run on the *same* core. Uninterrupted cycle-by-cycle overlap still depends on other runnable tasks, interrupts, and whether `0` and `1` are separate physical cores rather than SMT siblings.

## Architectural Flow: Single-Core Interleaving vs. Multi-Core Execution

We can trace how task scheduling differs when a single core interleaves tasks versus when multiple cores execute workers in parallel:

```text
CONCURRENT (1 Core, Interleaved)
Core 0: [Task A]──yield──[Task B]──yield──[Task A]──done──[Task C]

PARALLEL (2 Cores, Simultaneous)
Core 0: [Worker 1: Chunk 0 ────────────────────────]
Core 1: [Worker 2: Chunk 1 ────────────────────────]
```

Notice that **concurrency does not automatically create parallelism**, and **parallelism alone does not solve coordination**. If two parallel workers mutate shared memory without synchronization, race conditions and corrupted state occur regardless of core count.

## Problems Solved and Engineering Trade-Offs

Concurrency and parallelism address distinct systems bottlenecks, while introducing their own synchronization and operational costs:

1. **Latency Hiding vs. Throughput Scaling:** Concurrency keeps CPUs busy while tasks wait on network sockets, databases, or disk I/O. Parallelism increases raw compute throughput when tasks are CPU-bound and independent.

2. **Synchronization and Shared State Hazards:** Shared mutable data across concurrent or parallel tasks requires mutexes, atomics, channels, or immutable message passing. Poorly scoped locks cause deadlocks, priority inversion, or contention that erases multi-core gains.

3. **Context Switching and Cache Locality:** Excessive threads or frequent preemptive context switches add kernel overhead and evict hot CPU cache lines. Matching worker counts to workload type and core availability prevents thrashing.

4. **Observability and Debugging Complexity:** Non-deterministic scheduling orders make timing-dependent bugs harder to reproduce. Structured task lifetimes, bounded queues, and deterministic testing or tracing reduce failure modes.

In conclusion, concurrency is about structuring independent tasks to make overlapping progress, while parallelism is about executing work simultaneously across multiple cores. Choosing the right model—and pairing it with clean synchronization boundaries—determines whether a system stays responsive under I/O load and scales cleanly under heavy compute.