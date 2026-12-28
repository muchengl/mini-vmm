# Mini VMM roadmap

**Resume at Lesson 8 — Load a Linux 6.6 kernel into guest RAM.** The last verified code is [Lesson 7](../README.md#lesson-7--talk-to-a-guest-through-com1) on `lesson/07-serial` at `ef720f8`. Lessons 1–7 have independent Git branches. The following lessons are planned.

## Restart from Lesson 7

One vCPU on the main thread runs 16-bit guests at `0x1000` in 128 MiB of registered RAM. [hello.asm](../src/hello.asm) prints a greeting. [echo.asm](../src/echo.asm) reads lines over COM1 and handles `exit`. The console polls for input. The guest has no kernel, filesystem or shell yet.

At the checkpoint, all six CTest tests passed on a clean x86-64 Linux build, including the three live KVM tests. An interactive SSH session also verified typing, Backspace and `exit`.

1. On the Mac, read [README.md](../README.md) and [AGENTS.md](../AGENTS.md). Run `git status -sb` and review any local edits before switching branches. Start with `git switch -c lesson/08-linux-loader lesson/07-serial` to carry this checkpoint forward. If Lesson 8 already exists, resume there.
2. Follow the [EC2 guide](ec2.md) to check the lab state and connect. Once the host is running, run `./scripts/remote-build.sh --run` from the project root on the Mac. This uploads and builds the workspace and checks the KVM API version. The last verified value was `12`.
3. In the Ubuntu SSH terminal, check the baseline before changing the loader.

```sh
cd ~/mini-vmm
ctest --test-dir build --output-on-failure
./build/mini-vmm run build/hello.bin
./build/mini-vmm run build/echo.bin
```

Look for six passes with no skips and the greeting `Hello from Mini VMM!`. At the echo prompt, enter `hello`, check for `You typed: hello`, then enter `exit`. Both guests should finish with `Guest halted`.

## Lesson 8 — Linux image loader

**Question to answer first** — Which bytes of a `bzImage` belong in guest RAM, and where will the CPU start? Read the [Linux 6.6 x86 boot protocol](https://docs.kernel.org/6.6/arch/x86/boot.html), especially the setup header and 32-bit entry sections. Discuss the layout before implementing it.

1. **Prepare the input.** Obtain or build a reproducible x86-64 Linux 6.6-series `bzImage` on the lab host. Record the exact version, source, configuration and checksum. Keep generated images outside Git. The staged Ubuntu 24.04 QCOW2 file is a virtual disk for a later experiment.
2. **Parse the setup header.** Check file bounds, boot signature, `HdrS`, protocol version and supported image flags. The protected-mode portion starts at file offset `(1 + setup_sects) * 512`. Interpret a zero `setup_sects` as four. Keep file offsets separate from guest physical addresses.
3. **Load and inspect.** Extend [the loader](../src/loader.h) alongside the existing raw-image path. Choose a guest address compatible with the header, check alignment and space for decompression, and copy the protected-mode portion using [GuestMemory](../src/memory.h). Report the setup size, guest range and 32-bit entry address. Leave the vCPU stopped.
4. **Verify.** Use small test fixtures for truncated headers, invalid signatures, the zero-sector default and insufficient RAM. With the real image, compare the loaded bytes against the source range and verify that neighboring bytes are unchanged. Keep both raw guests working.

**Finish Lesson 8 when** the real kernel loads at a validated address, bad inputs fail clearly, and the existing tests and new loader tests pass. The first kernel logs come later. Update [CMake](../CMakeLists.txt) and the [remote upload list](../scripts/remote-build.sh) together if adding files.

## From a loaded kernel to a shell

The proposed route uses the 32-bit protected-mode entry point of an x86-64 kernel. Keep the current real-mode setup for the two assembly guests.

| Lesson | Work | Check before moving on |
| --- | --- | --- |
| 9 — Boot parameters | Build `boot_params`, the E820 memory map and the kernel command line with `console=ttyS0`. Reserve space for the initramfs. | Read the structures back from guest RAM and verify addresses, sizes and non-overlap. |
| 10 — CPU setup | Configure CPUID, a flat GDT, protected mode and the required registers. Point ESI at `boot_params`. | Check register state against the boot protocol and trace the first kernel entry or exit. |
| 11 — Kernel console | Configure interrupts and timers, support the UART registers Linux uses, and handle idle CPU halts. | Capture the Linux version and boot log over COM1. A missing root filesystem can still stop this boot. |
| 12 — BusyBox shell | Build an [initramfs](https://docs.kernel.org/6.6/filesystems/ramfs-rootfs-initramfs.html) with BusyBox and an executable `/init`. Connect the shell to the serial console. | Inside the guest, run `uname -r`, `ls`, `cd /tmp` and `pwd`. Confirm Linux 6.6 and a working interactive shell. |

## From a shell to compiling SQLite

| Lesson | Work | Check before moving on |
| --- | --- | --- |
| 13 — Bash | Include Bash, its runtime dependencies and writable space in the guest filesystem. | Run a Bash script that uses an array, writes a file and checks its contents. |
| 14 — VirtIO | Learn device discovery, feature negotiation and descriptor queues. | Have Linux recognize the device and verify a queue request and completion. |
| 15 — Persistent storage | Implement a VirtIO block device backed by a dedicated test disk. | Write a file in the guest, shut down cleanly, restart and read it back. |
| 16 — Native toolchain | Provide GCC, binutils, Make, libc, headers and sufficient guest RAM and workspace. | Compile and run a small C program entirely inside the guest. |
| 17 — SQLite | Stage SQLite sources for an offline build and compile the CLI in the guest. | Create a database on the persistent disk, insert a row, reboot and query it successfully. |

If compilation becomes the priority, try the toolchain in a larger RAM-backed filesystem first. Persistence still needs storage. Later experiments include networking, multiple vCPUs, pause and resume, snapshots, profiling and booting the Ubuntu disk.

## Keep the checkpoint useful

After each lesson, record its branch, the last verified result, any open issue and the next concrete task. Keep each lesson independently buildable and carry fixes forward through later branches. Separate simulated tests from live KVM results.
