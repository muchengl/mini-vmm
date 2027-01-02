# Mini VMM roadmap

**Resume at Lesson 9 — Configure the vCPU.** On `lesson/08-linux-loader`, [Lesson 8](../README.md#lesson-8--prepare-guest-memory-for-linux) prepares the kernel and its boot data in guest RAM. Next, discuss protected mode and the register state Linux expects on entry. The pinned image needs `EIP = 0x01000000` and `ESI = 0x7000`.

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

On the original Lesson 7 branch, look for six passes with no skips and the greeting `Hello from Mini VMM!`. At the echo prompt, enter `hello`, check for `You typed: hello`, then enter `exit`. Both guests should finish with `Guest halted`.

## Lesson 8 — Prepare guest memory for Linux

**Verified on the x86-64 EC2 host.** All five tests without KVM and all four live KVM tests passed. Linux 6.6.93 uses x86 boot protocol 2.15. The loader prepares memory and stops before creating a vCPU.

1. **Load the kernel.** [Steps 8.1–8.4](../README.md#81-fetch-the-kernel) fetch and inspect the image, check the layout, and copy 5,735,424 bytes from file offset `0x4000` to guest address `0x01000000`.
2. **Prepare boot data.** [Step 8.5](../README.md#85-tell-linux-where-to-find-its-boot-parameters) puts the setup header and E820 map in `boot_params` at `0x7000`. The relocated entry address goes in `code32_start`. The command line at `0x20000` selects `console=ttyS0`. The loader leaves 16 MiB free for a future initramfs.
3. **Verify memory.** [Step 8.6](../README.md#86-verify-the-prepared-memory) checks the kernel bytes and their boundaries, reads back the boot data and verifies the addresses and sizes. Run `ctest --test-dir build -V -R linux` after fetching the image on the lab host.

## From a loaded kernel to a shell

The proposed route uses the 32-bit protected-mode entry point of an x86-64 kernel. Keep the current real-mode setup for the two assembly guests.

| Lesson | Work | Check before moving on |
| --- | --- | --- |
| 9 — CPU setup | Configure CPUID, a flat GDT, protected mode and the required registers. Use the entry point and boot page address returned in `LinuxBootInfo` for EIP and ESI. | Check register state against the boot protocol and trace the first kernel entry or exit. |
| 10 — Kernel console | Configure interrupts and timers, support the UART registers Linux uses, and handle idle CPU halts. | Capture the Linux version and boot log over COM1. A missing root filesystem can still stop this boot. |
| 11 — BusyBox shell | Build an [initramfs](https://docs.kernel.org/6.6/filesystems/ramfs-rootfs-initramfs.html) with BusyBox and an executable `/init`. Connect the shell to the serial console. | Inside the guest, run `uname -r`, `ls`, `cd /tmp` and `pwd`. Confirm Linux 6.6 and a working interactive shell. |

## From a shell to compiling SQLite

| Lesson | Work | Check before moving on |
| --- | --- | --- |
| 12 — Bash | Include Bash, its runtime dependencies and writable space in the guest filesystem. | Run a Bash script that uses an array, writes a file and checks its contents. |
| 13 — VirtIO | Learn device discovery, feature negotiation and descriptor queues. | Have Linux recognize the device and verify a queue request and completion. |
| 14 — Persistent storage | Implement a VirtIO block device backed by a dedicated test disk. | Write a file in the guest, shut down cleanly, restart and read it back. |
| 15 — Native toolchain | Provide GCC, binutils, Make, libc, headers and sufficient guest RAM and workspace. | Compile and run a small C program entirely inside the guest. |
| 16 — SQLite | Stage SQLite sources for an offline build and compile the CLI in the guest. | Create a database on the persistent disk, insert a row, reboot and query it successfully. |

If compilation becomes the priority, try the toolchain in a larger RAM-backed filesystem first. Persistence still needs storage. Later experiments include networking, multiple vCPUs, pause and resume, snapshots, profiling and booting the Ubuntu disk.

## Keep the checkpoint useful

After each lesson, record its branch, the last verified result, any open issue and the next concrete task. Keep each lesson independently buildable and carry fixes forward through later branches. Separate simulated tests from live KVM results.
