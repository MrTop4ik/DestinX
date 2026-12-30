# DestinX: A 64-bit x86 Hobby Operating System

A 64-bit hobby OS kernel built from scratch in C and x86 Assembly.

<img src="assets/screen.png" alt="DestinX Screenshot" width="350"/>

## Tech Stack
* **Language:** C, x86 Assembly (NASM)
* **Architecture:** x86_64
* **Bootloader:** GRUB
* **Build System:** CMake
* **Emulator:** QEMU

## Current Features
* **Core & Memory:** GDT, IDT, 64-bit Paging (Higher Half Kernel), Physical/Virtual Memory Managers, Buddy & Slab Allocators, `KMAlloc` / `Vmalloc`.
* **Drivers & Subsystems:** Linear Framebuffer / Virtio GPU, QEMU Serial, PIT & LAPIC Timers, PCI (MSI/MSI-X), AHCI, RTC, PS/2 Keyboard.
* **Scheduling & Sync:** Round Robin multithreading scheduler, `Spinlock`, `Mutex`.
* **File System:** VFS and DFS (root mounting, read/write, Page Cache).
* **Userspace:** Ring 3 transition, Page Guard, Process isolation, ELF Parser, dynamic heap via `SYS_BRK`.

<details>
<summary><b>Implemented Syscalls (13)</b></summary>
<br>

| Syscall | Arguments | Description |
| :--- | :--- | :--- |
| `SYS_READ` | `fd`, `buf`, `len` | Read data from a file descriptor into a buffer. |
| `SYS_WRITE` | `fd`, `buf`, `len` | Write data from a buffer to a file descriptor. |
| `SYS_OPEN` | `path` | Create a `struct FILE` entry in the fd table and return its `fd`. |
| `SYS_CLOSE` | `fd` | Remove the `struct FILE` entry from the fd table (`0` on success). |
| `SYS_LSEEK` | `fd`, `offset`, `whence` | Reposition the file offset for a given descriptor. |
| `SYS_MMAP` | `addr`, `size`, `prot`, `flags`, `fd`, `offset` | Map virtual memory pages with specified flags. |
| `SYS_MUNMAP` | `addr` | Unmap memory previously allocated with `SYS_MMAP`. |
| `SYS_BRK` | `addr` | Move the current user process heap end to `addr`. |
| `SYS_EXIT` | `exit code` | Terminate the current thread. |
| `SYS_FSYNC` | `fd` | Flush cached data for a specific file to the storage device. |
| `SYS_SYNC` | — | Flush all cached data to the storage device. |
| `SYS_TIME` | — | Return the number of seconds elapsed since the UNIX epoch. |
| `SYS_EXIT_GROUP` | `exit code` | Terminate all threads belonging to the current process. |
</details>

## Roadmap & In Progress
- [ ] **Sleep**: blocking thread for certain time.
- [ ] **Writeback Thread**: thread that writebacks dirty pages from page cache to disk.
- [ ] **LibC**: libc support for user programs.

---

## Getting Started

### Requirements

| Tool | Arch Linux | Debian / Ubuntu / Linux Mint | Notes |
| :--- | :--- | :--- | :--- |
| **Cross-Compiler** (`x86_64-elf-gcc`) | `yay -S x86_64-elf-gcc` (AUR) or build from `source` or use `prebuilt` binaries | Build from `source` or use `prebuilt` binaries | Requires `-mno-red-zone` flag |
| **Assembler / Tools** (`nasm`, `cmake`, `grub`, etc.) | `sudo pacman -S nasm cmake qemu-full edk2-ovmf grub libisoburn` | `sudo apt install -y nasm cmake qemu-system-x86 ovmf grub-common grub-pc-bin xorriso` | Standard build and boot tools |
| **DFS Support** | Install via [`DFS repository`](https://github.com/MrTop4ik/DFS) | Install via [`DFS repository`](https://github.com/MrTop4ik/DFS) | Custom `DFS` utilities |

### Build & Run

Clone the repository:
```bash
git clone https://github.com/MrTop4ik/DestinX
cd DestinX
```

**Release (Default)**
Configure, build, and launch the OS in QEMU:
```bash
cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain/x86_64-elf.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build --target run
```

### Debugging

To build the kernel with debug symbols and start QEMU waiting for a debugger connection:
```bash
cmake -B build-debug -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain/x86_64-elf.cmake -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --target debug
```

In a separate terminal, attach **GDB** using the generated `kernel.sym` file inside the `build-debug` directory:
```bash
gdb build-debug/kernel.sym -ex "target remote :1234"
```

---

## Bug Tracker
* **TCG Accel**: Running via `tsg` accel sometimes can cause `Page Fault` (#PF).
* **Arch Linux UEFI Crash**: Booting on `Arch Linux` via `UEFI` triggers an immediate `Page Fault` (#PF).
* **SYSRETQ**: Currently, `sysretq` does not work correctly, so `iretq` is used instead.

## Cross-Platform Notice
The development workflow is heavily tuned for `ArchLinux`. If you are building on other systems, keep in mind:
* **Native Linux**: Paths to the `OVMF.fd` image vary significantly across distributions (e.g., Debian vs Fedora vs Arch).
* **Windows (Native)**: Requires specialized environments like `WSL2/MSYS2/Cygwin` to resolve standard GNU utils, toolchains, and grub-mkrescue.
* **macOS**: Standard QEMU syntax differs, and an explicit `cross-compiler` target configuration is strictly mandatory.