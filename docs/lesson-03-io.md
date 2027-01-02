# Lesson 3 — Host and guest I/O

[Previous lesson · Wrap KVM queries in C++](lesson-02-abstraction.md) · [All lessons](../README.md#lessons) · [Next lesson · Register guest RAM](lesson-04-vm-memory.md)

**How does a byte written by a guest reach the host terminal?** Start with the two sides of I/O and test the guest handler using a simulated exit.

## 3.1 Follow the two paths

[src/io.h](../src/io.h) declares two sets of free functions. [src/io.cpp](../src/io.cpp) implements both in the existing KVM target.

- **Host I/O.** `kvm::System` uses `io_open_device`, `io_control`, and `io_close` to talk to Linux. It still owns the descriptor and chooses which KVM requests to issue.
- **Guest I/O.** When a vCPU returns from `KVM_RUN` with `KVM_EXIT_IO`, the VMM can pass the shared mapping, its full size, and a `SerialConsole` wrapping the output stream to `io_handle_exit`. A byte write to COM1 port `0x3f8` goes to that stream. A read from `0x3fd` reports an empty transmitter. Resume the vCPU after `IO_HANDLED` so KVM can complete the instruction.

The [Lesson 6 run loop](lesson-06-vcpu.md) calls the guest handler. [Lesson 7](lesson-07-serial.md) adds keyboard input. The [I/O test](../src/io_test.cpp) exercises the handler with simulated exits.

## 3.2 Simulate an I/O exit

From `~/mini-vmm` on the Linux host, run this test after the [build](../README.md#build-and-run). It works without access to `/dev/kvm`.

```sh
ctest --test-dir build -V -R '^io$'
```

**Lesson 3 checkpoint.** Find the four bytes `A\0B\n` in the test. The handler uses the transfer count, so the zero byte in the middle reaches the output stream along with the other three bytes. The test also checks how the handler rejects a truncated mapping.
