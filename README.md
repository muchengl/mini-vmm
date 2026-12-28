# Mini VMM

Mini VMM is a hands-on project for building an x86-64 virtual machine monitor in C++20 with Linux KVM. The first operating system milestone is to boot Linux 6.6 directly and reach a BusyBox shell over a virtual serial port.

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

The next milestone is to boot Linux directly. The longer-term goal is a Linux development environment where you can build and run programs inside the VM.

1. Run a small x86 program in guest RAM and handle serial output (Lesson 6).
2. Exchange lines of text with a guest through COM1 (Lesson 7).
3. Load a Linux 6.6 kernel and a BusyBox initramfs directly into guest RAM. Extend the UART for the Linux serial driver so you can run `ls`, `cd`, and `pwd`.
4. Add a writable root filesystem with Bash, GCC, development headers, and Make. Include the SQLite source so the guest can compile the SQLite CLI, create a database, and run a query offline.
5. Add a virtual block device for persistent storage and test that the database survives a restart. Add virtual networking as a separate milestone.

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
