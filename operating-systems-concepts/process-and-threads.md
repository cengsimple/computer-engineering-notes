# Process and Thread Concepts: Operating Systems and C Perspective

When discussing concurrency and parallelism in modern operating systems, the first two concepts that come to mind are **Process** and **Thread**. The ability of an application to simultaneously update its user interface while downloading data over a network in the background is made possible by properly understanding and utilizing these two structures. In computer science literature, examining these concepts not merely through abstract definitions, but from the perspective of memory architecture and CPU scheduling, directly elevates systems programming skills.

In this article, we will explore how process and thread structures are managed by the operating system kernel, which memory regions are shared, and the costs of context switching between them. Additionally, we will examine both multi-process (`fork`) and multi-thread (`pthread`) creation mechanisms in the C programming language with detailed, educational comments.

## Fundamental Differences Between Processes and Threads

In computer science, a **Process** is the most fundamental and isolated unit of execution to which the operating system allocates resources such as memory space, file descriptors, security context, and CPU time. When an executable program is loaded from disk into memory, it becomes a process and is assigned a completely isolated **Virtual Address Space**. Thanks to this isolation, a memory error or crash occurring in one process cannot directly corrupt the memory space of another process; exchanging data between processes requires explicit **IPC (Inter-Process Communication)** mechanisms such as pipes, sockets, or shared memory.

A **Thread**, on the other hand, is the smallest unit of execution that lives within a process, shares the resources allocated to that process, and can be independently scheduled on the CPU by the operating system scheduler. When a process starts, it begins executing with a single default main thread and can spawn new threads within the same address space as needed. To track its own execution flow independently, each thread maintains its own private **Program Counter (PC)**, **CPU Register set**, and **Stack** region.

We can summarize the resource sharing and isolation boundaries between the two structures as follows:

* **Code (Text), Data/BSS, and Heap Segments:** All threads within the same process share these memory regions collectively. A memory block allocated on the heap via `malloc` or a global variable defined by one thread can be directly accessed by other threads within the same process. In different processes, these regions are completely isolated from one another.

* **Stack Segment:** The stack is never shared among threads; each thread has its own private stack area where it stores function calls, return addresses, and local variables. If two threads were to share the same stack space, concurrent function calls would immediately overwrite each other's local data and return addresses.

* **Open Files and System Resources:** Files opened by a process (file descriptors), network sockets, and signal handlers are shared in common by all threads under that process. Different processes do not share these resources by default; they can only inherit them via duplication in a parent-child relationship.

* **Fault Tolerance and Security:** If a single thread accesses an invalid memory address and causes a crash (such as a segmentation fault), the operating system terminates the entire process along with all other healthy threads inside it. Conversely, when an isolated process crashes, other processes continue running without interruption.

## Process Creation in C (The `fork` System Call)

On UNIX and Linux-based operating systems, the primary way to create a new process is by using the `fork()` system call. The moment `fork()` is invoked, the operating system duplicates the current process (the Parent Process) to create a new process (the Child Process) with identical code and memory contents. Modern operating systems optimize this duplication process using the **Copy-on-Write (COW)** technique; physical memory pages are shared for reading until one of the processes attempts a write operation, at which point only the modified page is copied.

In the following C example, two distinct child processes are created from a main parent process, demonstrating how memory isolation works in practice:

```c
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

// Global variable: Because each process has its own virtual address space,
// this variable is independently duplicated for each process after fork().
int global_counter = 100;

int main() {
    printf("[Main] Initial PID: %d | global_counter: %d\n", getpid(), global_counter);

    // Loop to create 2 child processes
    for (int i = 1; i <= 2; i++) {
        pid_t pid = fork();

        if (pid < 0) {
            // fork() returns a negative value on failure (e.g., insufficient system resources)
            perror("fork error");
            exit(EXIT_FAILURE);
        } 
        else if (pid == 0) {
            // THIS BLOCK IS EXECUTED ONLY BY THE CHILD PROCESS.
            // The child process modifies the copy in its own isolated memory space.
            global_counter += (i * 10);
            int local_val = i * 5;

            printf("  -> [Child %d] PID: %d, Parent PID: %d | global_counter: %d, local_val: %d\n",
                   i, getpid(), getppid(), global_counter, local_val);

            // Once the child finishes its task, it must call exit() so it does not
            // continue the loop and spawn unintended child processes of its own.
            exit(EXIT_SUCCESS);
        }
        // The parent process continues the loop from here and spawns the 2nd child process.
    }

    // The parent process waits for all spawned child processes to terminate.
    // Failing to wait can leave terminated children in a "zombie process" state.
    for (int i = 0; i < 2; i++) {
        wait(NULL);
    }

    // Because child processes modified their own isolated copies, the parent's value remains unchanged.
    printf("[Parent] All children finished. PID: %d | Final global_counter: %d\n",
           getpid(), global_counter);

    return 0;
}
```

When the code above is executed, each child process updates `global_counter` within its own address space, while the `100` value held by the parent process remains completely untouched. This behavior is a direct consequence of the strict memory isolation provided by process architecture.

## Thread Creation in C (The `pthread` Library)

For portable (POSIX-compliant) thread programming in C, the `pthread` (POSIX Threads) library is used. Unlike process creation, calling `pthread_create()` does not allocate a new virtual address space; instead, it launches a new execution flow that shares the existing process's memory space. Because global variables and the heap are shared across all threads, read and write operations performed on shared data are immediately visible to other threads.

In the following C example, two threads are spawned within the same process, illustrating the concepts of a **shared value** and a **thread-private stack** in action:

```c
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

int sharedCounter = 0;
pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void* threadWorker(void* arg) {
    // Retrieve the thread identifier passed as an argument
    int threadId = *(int*)arg;

    // THREAD-PRIVATE STACK: 'local_counter' is allocated on each thread's own stack.
    // Other threads cannot directly access or corrupt this local variable.
    int localCounter = 0;

    for (size_t i = 0; i < 100000; i++)
    {
        // Local variables belong solely to this thread; no synchronization is required.
        localCounter++;

        // To prevent a Race Condition when incrementing the shared variable,
        // we protect the critical section using a mutex lock.
        pthread_mutex_lock(&lock);
        sharedCounter++;
        pthread_mutex_unlock(&lock);
    }

    printf("  -> [Thread %d] Finished | localCounter (Stack): %d | sharedCounter (Snapshot): %d\n",
           threadId, localCounter, sharedCounter);

    return NULL;
}

int main() {
    pthread_t threads[2];
    int threadIds[2] = {1,2};

    printf("[Main] Creating threads... Initial sharedCounter: %d\n", sharedCounter);
    
    // Create 2 threads; each will execute the threadWorker function
    for (size_t i = 0; i < 2; i++)
    {
        if (pthread_create(&threads[i], NULL, threadWorker, &threadIds[i]) != 0) {
            perror("Pthread creation error");
            exit(EXIT_FAILURE);
        }
    }

    // The main thread waits for both created threads to complete their work (join).
    // Without joining, main() could return early and terminate the entire process and its threads.
    for (size_t i = 0; i < 2; i++)
    {
        pthread_join(threads[i], NULL);
    }

    // Release mutex resources
    pthread_mutex_destroy(&lock);

    // Since both threads incremented the same shared_counter 100,000 times, the final result is 200,000.
    printf("[Main] All threads finished. Final sharedCounter: %d\n", sharedCounter);

    return 0;
}
```

To compile this program on Linux or macOS systems, you must link the pthread library using `gcc -pthread program.c -o program`. In this example, `local_counter` stays isolated on each thread's private stack, while `shared_counter` lives in shared memory and is protected by `pthread_mutex_t` against race conditions—guaranteeing a final sum of 200,000, though not the execution order between threads. Because `printf` runs after each thread finishes its 100,000 iterations, the first thread to print shows a `shared_counter` snapshot reflecting the combined increments made by both threads up to that point (such as `146056` rather than `1000` or a fixed value), while the final thread to finish observes `200000`.

> **Note:** For a deeper look at locks, race conditions, and semaphores, read [mutex-and-semaphores.md](./mutex-and-semaphores.md).

![Process and Threads Comparison](assets/process-and-threads.jpeg)

## Context Switching and Performance Analysis

Operating systems use the **Context Switch** mechanism to give the illusion of executing dozens of tasks simultaneously even on a single CPU core. When the scheduler preempts the CPU time of one execution unit to switch to the next, it saves the current execution state (CPU registers, program counter, and stack pointer) to memory and loads the saved state of the incoming unit onto the processor. This operation occurs both between different processes and between different threads within the same process.

However, **context switching between threads is significantly faster and more performant than context switching between processes.** From a computer architecture standpoint, three primary factors account for this performance advantage:

1. **Virtual Memory Map and TLB (Translation Lookaside Buffer) Preservation:** When switching between two different processes, the operating system must switch the active Page Table. This change invalidates (flushes) the on-chip **TLB** cache—which rapidly translates virtual addresses into physical addresses—causing substantial latency (TLB misses) as the new process accesses memory. Because threads within the same process share the same virtual address space, the page table remains unchanged and the TLB entries stay intact.

2. **CPU Cache (L1/L2/L3) Locality:** Threads executing within the same process frequently access common data structures and the same code segment. Consequently, when switching from one thread to another, there is a high probability that relevant data remains valid in the processor's L1 and L2 caches. Switching to a different process, by contrast, results in cache lines being heavily evicted and overwritten by the new process's working set.

3. **Lighter State Management:** Creating a new process or switching between processes requires kernel-level management of extensive data structures, including file descriptor tables, memory mappings, and security contexts. During a thread switch, the address space remains constant, so only the CPU register set, program counter, and stack pointer need to be updated.

In conclusion, for tasks requiring high-frequency communication, shared state, and low latency, a **thread** architecture delivers superior performance. Conversely, for applications where strict security isolation and fault tolerance are paramount—such as modern web browsers isolating each tab into its own separate process—choosing a **process** architecture remains the soundest engineering decision.