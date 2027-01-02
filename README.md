# Mini VMM

Mini VMM is a hands-on project for building an x86-64 virtual machine monitor in C++20 with Linux KVM. The first operating system milestone is to boot Linux 6.6 directly and reach a BusyBox shell over a virtual serial port.

**Resume here** — [Lesson 8](#lesson-8--prepare-guest-memory-for-linux) puts the kernel, boot parameters and serial command line in guest RAM. [Lesson 9](docs/roadmap.md#from-a-loaded-kernel-to-a-shell) will configure the vCPU to use them.

## Development environment

Edit the source locally. Build, debug, and run it on an x86-64 Linux host with read and write access to `/dev/kvm`. The optional [EC2 lab](infra/README.md) provides an Ubuntu 24.04 host with a C++20 compiler, CMake, Ninja, and nested virtualization. The examples below assume a Mac development machine and a remote Linux host.

## Lesson 1 — Query the KVM API version

The first program opened `/dev/kvm`, queried the running kernel with `KVM_GET_API_VERSION`, and compared the result with `KVM_API_VERSION` from the Linux headers. You can review the original implementation with `git show 0f1eda5c6:src/main.cpp`.

## Lesson 2 — Put KVM queries behind a C++ interface

Start with [src/main.cpp](src/main.cpp), then read [include/kvm.hpp](include/kvm.hpp) and [src/kvm.cpp](src/kvm.cpp). The executable links against `libkvm.a`. Its `kvm::System` object owns one host file descriptor. The constructor opens it, and the destructor closes it even when a query throws an exception. Copying is disabled so two objects cannot accidentally close the same descriptor.

| Library method | Linux request | What it tells us |
| --- | --- | --- |
| `checked_api_version()` | `KVM_GET_API_VERSION` | Whether the running kernel matches the API version in our headers |
| `supports_user_memory()` | `KVM_CHECK_EXTENSION` with `KVM_CAP_USER_MEMORY` | Whether our process can supply guest RAM |
| `vcpu_mmap_size()` | `KVM_GET_VCPU_MMAP_SIZE` | How many bytes to map for communication with KVM per vCPU |

All three queries use the system descriptor. They do not create a VM. See the [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html) for the descriptor type each request accepts.

## Lesson 3 — Host and guest I/O

[src/io.h](src/io.h) declares two sets of free functions. [src/io.cpp](src/io.cpp) implements both in the existing KVM target.

- **Host I/O.** `kvm::System` uses `io_open_device`, `io_control`, and `io_close` to talk to Linux. It still owns the descriptor and chooses which KVM requests to issue.
- **Guest I/O.** When a vCPU returns from `KVM_RUN` with `KVM_EXIT_IO`, the VMM can pass the shared mapping, its full size, and an output stream to `io_handle_exit`. A byte write to COM1 port `0x3f8` goes to that stream. A read from `0x3fd` reports an empty transmitter. Resume the vCPU after `IO_HANDLED` so KVM can complete the instruction.

The Lesson 6 run loop calls the guest handler. Lesson 7 adds keyboard input. The [I/O test](src/io_test.cpp) exercises the handler with simulated exits.

## Lesson 4 — Create a VM and register guest RAM

Run `./build/mini-vmm create` on the Linux host. Follow the VM constructor and `register_ram` in [src/main.cpp](src/main.cpp). The command creates a temporary VM, registers one 128 MiB region, prints its guest address range, and releases it. There is no vCPU or guest code yet.

1. **Create the machine.** [vm.h](src/vm.h) declares `Vm`. Its [constructor](src/vm.cpp) sends `KVM_CREATE_VM` to the system descriptor. KVM returns a separate descriptor for the empty VM.
2. **Map the bytes.** `Vm::add_ram` creates a [GuestMemory](src/memory.h). Its [constructor](src/memory.cpp) calls `mmap` to obtain a zero-filled, writable region in the host process. The size must be a positive multiple of the host page size.
3. **Connect the two.** `Vm::add_ram` sends `KVM_SET_USER_MEMORY_REGION` to the VM descriptor. Slot 0 maps guest physical addresses `0x00000000` through `0x07ffffff` to the host mapping. Registration gives KVM the address and length of the existing bytes.
4. **Release the resources.** The VM owns the registered memory. On normal exit, the VM destructor closes the VM descriptor before `GuestMemory` calls `munmap`. If registration fails, the temporary memory owner releases the mapping automatically.

For example, `ram.bytes(0x1000, 4)` gives the loader a four-byte view starting 4,096 bytes into the mapping. Writes through that view change the bytes a future vCPU will see at physical addresses `0x1000` through `0x1003`. The [memory test](src/memory_test.cpp) checks that views share the same bytes and out-of-range requests fail.

To observe the VM and memory operations directly, run `strace -e trace=ioctl,mmap,munmap,close ./build/mini-vmm create` on Ubuntu. Find `KVM_CREATE_VM` and follow the descriptor it returns. The earlier mappings belong to program startup.

## Lesson 5 — Load a raw guest binary

To verify loading without executing the guest, run the loader tests from `~/mini-vmm` on the Linux host.

```sh
ctest --test-dir build -V -R loader
```

1. **Build the guest.** [hello.asm](src/hello.asm) is a 16-bit x86 program written in Intel syntax for GNU `as`. It sends a greeting to COM1 and halts when executed. [CMake](CMakeLists.txt) assembles it to an object file, then uses GNU `ld` to resolve the message address and emit a flat binary. The linker and loader share `RAW_LOAD_ADDRESS` (`0x1000`).
2. **Load the bytes.** A raw image has no header. The [loader](src/loader.cpp) checks the file size, obtains a bounds-checked view with `ram.bytes()`, and reads the file directly into that view. The [image metadata](src/loader.h) records the load address as the entry point because the first byte is our first instruction.
3. **Verify the mapping.** [GuestMemory::write](src/memory.cpp) copies a buffer into guest RAM. `read` copies bytes back out. The [loader test](src/loader_test.cpp) places marker bytes immediately before and after the destination, loads the file, reads back the full image, and compares it with an independent file read. Both markers must remain unchanged.

The `loader` test uses an anonymous memory mapping. The `loader_kvm` test repeats the check in RAM registered with a live KVM VM and skips if `/dev/kvm` is inaccessible. The standalone `load` command is available on the `lesson/05-loader` branch.

## Lesson 6 — Execute the guest on one vCPU

The `run` command loads the image into guest RAM and starts the vCPU at the image's entry point. From `~/mini-vmm` on the Linux host, run the guest and its live KVM test.

```sh
./build/mini-vmm run build/hello.bin
ctest --test-dir build -V -R vcpu_kvm
```

The guest prints `Hello from Mini VMM!` over COM1. The host prints `Guest halted` after it sees `KVM_EXIT_HLT`.

1. **Create CPU 0.** Follow the `run` command in [main.cpp](src/main.cpp) into [Vcpu](src/vcpu.cpp). The constructor sends `KVM_CREATE_VCPU` to the VM descriptor and maps the returned vCPU descriptor. This shared mapping carries exit details and I/O bytes. Guest RAM still holds the program.
2. **Set the entry point once.** On the fresh x86 vCPU, `setup_real_mode` sets the code segment base and selector to zero and points the instruction pointer at the loader's entry point, `0x1000`.
3. **Enter the guest once.** [Vcpu::run_once](src/vcpu.h) issues one blocking `KVM_RUN` on the main thread. It returns a pointer to the exit data, valid until the next run, or `nullptr` if interrupted. One call can execute many instructions.
4. **Decide when to resume.** `run_until_halt` retries interruptions, passes port I/O to [io_handle_exit](src/io.cpp), and reenters KVM to finish each transfer. It treats a halt as completion for this guest and reports unexpected exits as errors.

Trace the calls with `strace -e trace=ioctl ./build/mini-vmm run build/hello.bin`. For this guest, expect 22 serial writes including carriage return and newline, then one halt. The [live test](src/vcpu_test.cpp) handles the first byte separately, resumes through the loop and compares the complete output. CTest skips it when `/dev/kvm` is inaccessible and limits it to 10 seconds.

## Lesson 7 — Talk to a guest through COM1

In an interactive SSH terminal, run `./build/mini-vmm run build/echo.bin` from `~/mini-vmm`. Wait for the prompt, type a line and press Enter. Type `exit` on its own line to halt.

```text
Welcome to Mini VMM!
> hello
You typed: hello
> Lesson 7
You typed: Lesson 7
> exit
Guest halted
```

The host terminal displays your keystrokes and handles Backspace before Enter. The guest prints the prompt and each `You typed` reply. The VMM prints `Guest halted` after the guest executes `hlt`.

Follow one byte from the keyboard through [serial.cpp](src/serial.cpp), [io.cpp](src/io.cpp) and [echo.asm](src/echo.asm).

| Guest operation | What happens on the host |
| --- | --- |
| Read line status at `0x3fd` | The console waits up to 10 ms for input and buffers one byte. Bit 0 changes the status from `0x60` to `0x61` when a byte is ready. Rechecking status preserves that byte. |
| Read data at `0x3f8` | The I/O handler puts the buffered byte in the shared KVM mapping. On reentry KVM completes the guest's `in` instruction and the byte appears in `AL`. |
| Write data at `0x3f8` | The handler sends the guest's `out` byte to standard output and flushes it so the prompt appears immediately. |

This is a polling console. It implements the data and line status registers and leaves UART interrupts for a later lesson. The guest keeps the first 80 printable ASCII characters of each line. Ctrl-D on an empty terminal line or the end of a pipe sends a single Ctrl-D byte to the guest, which halts. Use `ctest --test-dir build -V -R echo_kvm` to check the conversation with scripted input on live KVM.

## Lesson 8 — Prepare guest memory for Linux

The loader prepares two addresses for the next lesson. The vCPU will start fetching instructions at `0x01000000` and will pass `0x7000` in `ESI` so Linux can find the machine description. These are guest physical addresses in our 128 MiB VM.

### 8.1 Fetch the kernel

Run this from the project root on macOS or Linux with Python 3.8+ and curl. This step needs no VM or KVM access.

```sh
./scripts/linux-image.py
```

The [script](scripts/linux-image.py) downloads the standalone [OpenWrt 24.10.2 x86-64 generic kernel](https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/openwrt-24.10.2-x86-64-generic-kernel.bin) (Linux 6.6.93, [build configuration](https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/config.buildinfo)). It checks the pinned [SHA-256](https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/sha256sums) before saving the file as `images/openwrt-24.10.2-x86-64/bzImage`. Each subsequent run verifies the cached file offline and prints the same header. If the checksum fails, move the suspect file aside and rerun the script.

### 8.2 Read the setup header

Compare the script's table with the bytes on disk. The first command below sets the filename. The two dumps show the setup header and the start of the protected-mode code.

```sh
image=images/openwrt-24.10.2-x86-64/bzImage
hexdump -C -s 0x1f0 -n 128 "$image"
hexdump -C -s 0x4000 -n 16 "$image"
```

1. At offset `0x1fe`, read `55 aa` as the little-endian number `0xaa55`. At `0x202`, read `48 64 72 53` as the four ASCII characters `HdrS`.
2. At `0x1f1`, `1f` means 31 setup sectors. Add one boot sector to get `(1 + 31) * 512 = 0x4000`. The second dump starts there with `fc fa`. The remaining 5,735,424 bytes include startup code and the compressed kernel.
3. Compare the file offset with the guest addresses. The header's default `code32_start` is 1 MiB. This relocatable kernel prefers 16 MiB (`pref_address`) and requests 16 MiB alignment. For the [32-bit boot protocol](https://docs.kernel.org/6.6/arch/x86/boot.html#bit-boot-protocol), execution will start at the guest address we choose for those bytes. The loader must also check space for `init_size` (27,414,528 bytes).

To inspect another x86-64 image without a download or checksum comparison, run `./scripts/linux-image.py --inspect path/to/bzImage`. The script reports the detected protocol and stops if it differs from 2.15.

### 8.3 Select the loader

Follow [linux_boot_protocol](src/linux_loader.cpp) in the [loader API](src/loader.h). It needs only the first 520 bytes to verify the signatures and read the two bytes at `0x206`. For example, `0f 02` is little-endian `0x020f`, protocol 2.15. The release string `6.6.93` is for display and may be absent.

`inspect_linux_image` calls the only supported parser, `parse_2_15`, for [x86 boot protocol 2.15](https://docs.kernel.org/6.6/arch/x86/boot.html). Other versions produce an error before any write to RAM. The parser checks the 64-bit flag, setup and kernel sizes, placement and initialization space. If the image includes a `kernel_info` block, the parser also checks its `LToP` signature and lengths.

### 8.4 Load the protected-mode code

After the remote build, run these commands from `~/mini-vmm` on the Linux lab host.

```sh
./scripts/linux-image.py
./build/mini-vmm load-linux images/openwrt-24.10.2-x86-64/bzImage
ctest --test-dir build -V -R linux
```

Follow [`prepare_linux_kernel`](src/linux_boot.cpp) to see the two steps that prepare guest RAM.

1. `load_linux_image` validates the entire layout before the first write, then copies `syssize * 16` bytes starting just after setup. For the pinned kernel, file offset `0x4000` becomes guest address `0x01000000`, the future 32-bit entry point.
2. `prepare_boot_params` uses the validated setup header and the chosen entry point to write the boot page and serial command line. The command exits without creating a vCPU.

### 8.5 Tell Linux where to find its boot parameters

How will Linux find the command line? The [32-bit boot protocol](https://docs.kernel.org/6.6/arch/x86/boot.html#bit-boot-protocol) tells Linux to look in `ESI` for the address of a 4 KiB structure called `boot_params`. The VMM chooses where to put this structure. Linux calls it the [zero page](https://docs.kernel.org/6.6/arch/x86/zero-page.html) even when it lives at a nonzero address.

For our pinned image, follow the two addresses that Lesson 9 will put into registers. At entry, the segments will be flat and paging disabled, so these addresses refer directly to guest RAM.

```text
EIP = 0x01000000  -->  startup_32 (the first kernel instructions)

ESI = 0x00007000  -->  boot_params
                       +0x1e8  e820_entries = 3
                       +0x214  code32_start = 0x01000000
                       +0x228  cmd_line_ptr = 0x00020000  -->  "console=ttyS0\0"
                       +0x2d0  e820_table[0..2]
```

For example, `0x7000 + 0x228 = 0x7228`. The four bytes at `0x7228` hold a pointer. Linux follows it to read the text at `0x20000`. The E820 memory map lives inside the page itself, starting at `0x72d0`.

[`prepare_boot_params`](src/linux_boot.cpp) starts with a zeroed page, copies just the setup header from the image and updates `code32_start` to match the relocated kernel. It adds the command-line pointer and three E820 entries. The first 640 KiB is usable RAM, the legacy PC device area up to 1 MiB is reserved, and the rest of RAM is usable.

| Guest physical addresses (inclusive) | Contents in our 128 MiB VM |
| --- | --- |
| `0x00007000–0x00007fff` | Boot parameters, including the setup header and E820 map |
| `0x00020000–0x0002000d` | Serial console command line with its terminating zero |
| `0x01000000–0x015783ff` | Kernel bytes copied from the image |
| `0x01000000–0x02a24fff` | Space Linux needs during initialization, including the copied bytes |
| `0x07000000–0x07ffffff` | 16 MiB left free for a future initramfs |

The initramfs space is a loader placement choice. It remains usable RAM in E820. Both ramdisk fields stay zero until we supply an archive.

### 8.6 Verify the prepared memory

[`linux_loader`](src/linux_loader_test.cpp) uses synthetic headers to check bounds, overlap and failed loads. `linux_image` compares all 5,735,424 loaded bytes and both neighboring bytes, then checks the boot page, memory map and command line in anonymous memory. `linux_image_kvm` repeats the checks in KVM-registered RAM. The two image tests skip if the file is missing, and the live test also skips without KVM access.

## Build and run

Run the following command from the project root on your Mac while the instance is running. For the first connection, follow the [EC2 guide](docs/ec2.md#3-wait-for-readiness-and-connect) to verify the SSH host key.

```sh
./scripts/remote-build.sh --run
```

The script reads the instance ID from Terraform state, checks the AWS account and current public IP with EC2, then uploads the files and builds in Debug mode over SSH. A successful run ends with `KVM API version: 12`. Omit `--run` to upload and build only. The script never starts or stops the instance.

Edit the source on your Mac. Each upload replaces only the files in the [upload list](scripts/remote-build.sh) under `~/mini-vmm/` on Ubuntu. The remote `build/` and `images/` directories stay in place. When adding source files, update both [CMakeLists.txt](CMakeLists.txt) and the upload list.

To rebuild and run directly on Ubuntu, use the remote copy.

```sh
cd ~/mini-vmm
./scripts/build.sh
ctest --test-dir build --output-on-failure
./build/mini-vmm version
./build/mini-vmm info
./build/mini-vmm create
./build/mini-vmm run build/hello.bin
./build/mini-vmm run build/echo.bin
```

Running without arguments is equivalent to `version`. To see the system calls behind `info` on Ubuntu, run `strace -P /dev/kvm -e trace=openat,ioctl,close ./build/mini-vmm info`.

## Guest boot plan

The [roadmap](docs/roadmap.md) covers direct Linux boot, an interactive BusyBox shell, Bash scripts, persistent storage and compiling SQLite inside the guest. Each lesson has a check you can run before moving on.

Direct boot lets the VMM choose the kernel and initial filesystem. Linux can later mount a disk as its root filesystem. The [Ubuntu 24.04 Minimal amd64 cloud image](https://cloud-images.ubuntu.com/minimal/releases/noble/release/) is an optional QCOW2 disk, separate from the bootable kernel. The lab convention is to keep it under `~/mini-vmm/images/ubuntu-24.04-minimal-amd64/` with its source URL and signed checksums.

## Lab operations

Run the local commands from the project root. Terraform manages the lab, the AWS CLI queries the instance and changes its power state, and OpenSSH connects to the host.

| Task | Guide |
| --- | --- |
| Check the account, look for an existing lab, and preview the first deployment | [Terraform quick start](docs/terraform-quickstart.md) |
| Start the instance, connect, and verify KVM | [EC2 guide](docs/ec2.md) |
| Stop compute and keep the disk | [Stop the instance](docs/ec2.md#5-stop-the-instance-and-keep-the-disk) |
| Resize the disk, update SSH access, or remove the lab | [Infrastructure guide](infra/README.md) |

## Local infrastructure checks

Run `terraform -chdir=infra init` once per checkout to install the providers. The tests use simulated AWS and HTTP providers and a test public key. You can run them without an AWS login or a personal SSH key.

```sh
terraform -chdir=infra fmt -check -recursive
terraform -chdir=infra validate
terraform -chdir=infra test
```

Keep the provider lock file and the example variables file under version control. Keep local variables, state, plans, private keys, and guest images out of Git.
