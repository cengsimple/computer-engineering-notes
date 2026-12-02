# File Descriptors in Linux

When working with systems programming and operating systems on Linux, you will frequently encounter two closely linked concepts: the **"Everything is a file"** design philosophy and **file descriptors** (`fd`). Together, they explain how Linux presents disk files, terminals, pipes, sockets, and kernel interfaces through a consistent I/O model while keeping internal kernel objects safely isolated from user space.

In this article, we will examine what "Everything is a file" means in practice, how standard file descriptors and `/proc/<PID>/fd` work, how the Linux kernel tracks file descriptors using internal data structures, how a single `read`/`write` interface works across different resource types in C, and what problems and advantages file descriptors bring.

## What is the philosophy of "Everything is a file in linux" synonym

Rather than creating separate APIs and data models for every I/O target, UNIX and Linux treat many resources as byte- or stream-oriented objects that can be opened, read, written, and closed through a unified set of system calls (`open`, `read`, `write`, `close`).

We can group the main resource categories exposed through this model as follows:

- **Regular Files and Directories:** Standard files on disk or in-memory filesystems, along with directory entries that map names to underlying objects.

- **Device Nodes (`/dev`):** Block devices (such as disks), character devices (such as terminals under `/dev/pts/*`), and pseudo-devices (such as `/dev/null` or `/dev/urandom`).

- **Pipes and Sockets:** Unidirectional or bidirectional communication channels between processes, as well as network or UNIX domain sockets.

- **Pseudo-Filesystems (`/proc`, `/sys`):** Kernel-generated interfaces that expose process state, hardware details, and kernel tunables as file-like entries.

> **Note:** "Everything is a file" is a design philosophy rather than an absolute rule. Some kernel mechanisms—such as shared memory regions—do not fit file semantics directly, yet the common interface covers the vast majority of Linux I/O workflows.

## Standard File Descriptors and `/proc/<PID>/fd`

When a process opens a file, socket, pipe, or device, the kernel creates a representation of that open session and returns a small, non-negative integer called a **file descriptor** (`0`, `1`, `2`, `3`, and so on). Instead of handing raw kernel pointers to user space, the kernel gives the process a numeric index into its own per-process descriptor table.

By convention, every standard process starts with three open file descriptors:

| FD Number | Standard Name | Symbolic Constant | Default Target |
| :--- | :--- | :--- | :--- |
| `0` | Standard Input (`stdin`) | `STDIN_FILENO` | Keyboard or redirected input |
| `1` | Standard Output (`stdout`) | `STDOUT_FILENO` | Terminal screen or redirected output |
| `2` | Standard Error (`stderr`) | `STDERR_FILENO` | Terminal screen or redirected error output |

You can inspect the active descriptors of a running process through `/proc/<PID>/fd` (or `/proc/self/fd` for the current process):

```bash
ls -l /proc/self/fd
```

Each entry appears as a symbolic link pointing to the underlying target—such as `/dev/pts/0`, a file path, `pipe:[...]`, `socket:[...]`, or `anon_inode:[...]`.

## Kernel Data Structures: How `fd` Maps to a Resource

Inside kernel space, a file descriptor is not a standalone object holding the resource itself; it is an **index into a per-process table** that stores pointers to `struct file` instances.

When a process invokes a system call such as `open` or `write`, execution crosses from user space into kernel space and moves through the Virtual File System (VFS) using these core structures:

1. **`task_struct`:** Represents a process or task in the kernel and contains `files` (`struct files_struct *`), which points to the process's open file descriptor table manager.

2. **`files_struct`:** Holds per-process descriptor table metadata, including a reference count (`count`), a synchronization lock (`file_lock`), a hint for the next free descriptor (`next_fd`), an embedded default array (`fd_array`), and `fdt` (`struct fdtable __rcu *`), pointing to the active descriptor table.

3. **`fdtable` (`fdt`):** Tracks the current capacity (`max_fds`), bitmasks for open descriptors (`open_fds`) and `close_on_exec` flags (`close_on_exec`), and `fd` (`struct file __rcu **fd`), a pointer to an array of `struct file *` pointers that can grow if a process opens more descriptors than fit in the initial array.

4. **`struct file`:** Represents an open file description in the kernel. It stores per-open-session state such as the current file offset (`f_pos`), access flags (`f_flags`), an operation table pointer (`f_op` / `const struct file_operations *`), `f_inode`, and `private_data` (such as `struct socket *` for sockets or `pipe_inode_info *` for pipes).

We can visualize the lookup chain from user space to kernel space as follows:

```text
[USER SPACE]
  write(fd, buf, len)
         │
         ▼  (syscall)
[KERNEL SPACE]
  current (task_struct)
    │
    ▼  ->files
  files_struct
    │
    ▼  ->fdt
  fdtable
    │
    ▼  ->fd[fd]
  struct file
    ├── f_pos
    ├── f_flags
    ├── f_inode / private_data
    └── f_op->write / write_iter
```

Notice that `struct file` does not rely on a single hardcoded "type" tag to determine how I/O behaves. Instead, the **kernel** initializes `struct file` and fills in `f_op`, `f_inode`, and `private_data` based on the resource being opened. As a result, a single process can hold both a regular file (`fd[3]`) and a socket (`fd[4]`) in its `fd[]` array and operate on both through common system calls while the kernel dispatches to the appropriate `f_op` handlers.

![File descriptors in linux](assets/file-descriptors-in-linux.jpeg)

## Unified I/O in C Across Different Sources

Because `read()` and `write()` operate on file descriptors, the same loop can transfer bytes from a regular file into a `pipe()`, and then from the pipe to `STDOUT_FILENO` (`1`), without the helper function needing to know whether a descriptor refers to a file, pipe, or terminal:

```c
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>

/* This function does not care whether fd is a file, a terminal, or a pipe */
void writeLine(int fd, const char *msg){
    size_t len = strlen(msg);
    write(fd, msg, len);
}

int main(void) {
    const char *msg = "Hello via file descriptor!\n";

    /* 1. Write to terminal (stdout -> fd 1) */
    writeLine(STDOUT_FILENO, msg);

    /* 2. Write to a regular file using the exact same function */
    int fileFd = open("output.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fileFd >= 0) {
        writeLine(fileFd, msg);
        close(fileFd);
    }

    return 0;
}
```

When compiled with `gcc -Wall -Wextra fd_example.c -o fd_example` and run, the program writes to a disk file, pushes that data through a pipe, and outputs it to `stdout` using the exact same descriptor-based read/write pattern.

## Problems Solved and Key Advantages

File descriptors emerged to solve practical systems engineering problems: **avoiding separate APIs for every I/O source**, **preventing user-space programs from directly accessing or mutating kernel structures**, and **allowing external callers (such as a shell) to rewire a process's standard streams without changing its code**.

In terms of engineering benefits, file descriptors provide several clear advantages:

1. **Uniformity and Composability:** A single set of system calls (`read`, `write`, `close`, and I/O multiplexing interfaces) works across regular files, pipes, sockets, and devices, making modular programs and pipelines straightforward to build.

2. **Security and Kernel Isolation:** A process only holds an integer index rather than a kernel pointer. The kernel validates descriptor bounds, access modes, and permissions on every call (returning `-EBADF` for invalid or closed descriptors), protecting internal kernel state.

3. **Flexible Redirection and Pipelines (`>`, `2>`, `|`):** Because descriptor slots map open file descriptions per process, a shell or parent process can rebind `stdin` (`0`), `stdout` (`1`), or `stderr` (`2`) to files or pipes before or after `fork`/`exec` without altering the child program's logic.

4. **Controlled Lifetime and Sharing:** Reference counting on `struct file` and descriptor tables allows the kernel to coordinate shared offsets and safe resource cleanup across `fork()`, descriptor duplication, and `close()`.

In conclusion, file descriptors connect user-space programs to kernel-managed I/O objects through a simple, well-structured table lookup (`task_struct -> files_struct -> fdtable -> fd[] -> struct file`). By hiding underlying resource complexity behind a small integer handle, Linux achieves a clean, safe, and highly composable I/O architecture.

## What Is an Inode, and How Does It Differ from a File Descriptor?

While a **file descriptor (`fd`)** is a per-process handle to an *open session* on a resource, an **inode** (index node) is a kernel-level data structure that represents the *underlying object itself* (such as a regular file, directory, device, or pipe) on a filesystem.

In short: an **inode** describes *what the object is and where its data/metadata lives*, whereas a **file descriptor** is *a process's numbered reference to an open handle* pointing to that object through a `struct file`.

### What Does an Inode Store and Do?

An inode holds metadata and location information about a filesystem object—**not** its human-readable filename (filenames live in directory entries / `dentry` structures that map names to inode numbers). Typical information kept in an inode includes:

- **File Type and Permissions:** Whether it is a regular file, directory, symlink, or device node, along with read/write/execute permission bits (`rwxr-xr-x`).
- **Ownership and Timestamps:** User ID (`UID`), group ID (`GID`), and timestamps such as creation/change (`ctime`), modification (`mtime`), and access (`atime`).
- **Size and Link Count:** File size in bytes and the hard-link count (how many directory entries point to this same inode).
- **Data Block Pointers / Extents:** Where the actual data blocks live on disk or in the filesystem.

### Why Is the Inode Important?

- **Separates Names from Data:** Because filenames are separate from the inode, renaming or moving a file (`mv`) does not copy its data blocks—it only updates directory entries while keeping the same inode number.
- **Enables Hard Links:** Multiple filenames in directories can point to the exact same inode number. The underlying data is only freed when the link count drops to zero and no open file descriptors still reference it.
- **Centralizes Metadata and Access Control:** The kernel uses the inode to enforce permissions, track file size, and coordinate filesystem operations consistently regardless of how many paths or processes access the resource.

### File Descriptor vs. Inode: Key Differences

| Aspect | File Descriptor (`fd`) | Inode (`struct inode`) |
| :--- | :--- | :--- |
| **Scope** | Per-process (index in `files_struct` / `fdtable`) | Per-filesystem object (shared across processes opening the same file) |
| **Lifetime** | Exists while open in that process (until `close()` or `exec` with `O_CLOEXEC` / process exit) | Persists on disk/filesystem as long as hard links or open references exist |
| **Session State** | Tied to `struct file` (current read/write offset `f_pos`, open flags like `O_APPEND`) | Does **not** store per-open read/write cursor (`f_pos`) |
| **Role** | Number passed to `read()`, `write()`, `close()`, `poll()`, etc. | Stores metadata (`mode`, `uid`/`gid`, `size`, timestamps) and data block pointers |

### How They Fit Together

```text
Process fd table          Open File Description       Filesystem Metadata
----------------          ---------------------       -------------------
fd = 3  ──▶  struct file  ─────────────────────▶  struct inode
               ├── f_pos (offset)                   ├── mode & permissions
               ├── f_flags (O_RDWR, O_APPEND)       ├── uid / gid & size
               └── f_op (read / write ops)          └── data block pointers
```

If two processes open the same file independently, each gets its own `fd` and its own `struct file` (with its own `f_pos` cursor), while both `struct file` instances point to the **same `struct inode`** representing the underlying file. We can see what inode holds for object its point in the below.

```text
dentry ("report.txt") ──▶ inode (104857)
                           ├── type & permissions (rw-r--r--)
                           ├── UID / GID & size
                           ├── timestamps
                           ├── hard link count
                           └── data blocks -> [block 401][block 402]...
```
Here is the full detailed view of file descriptors and inodes.

![Inode and file descriptors](assets/file-descriptor-and-inodes.jpeg)