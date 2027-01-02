# Lesson 6 — Execute the guest on one vCPU

[Previous lesson · Load a raw binary](lesson-05-loader.md) · [All lessons](../README.md#lessons) · [Next lesson · Talk over COM1](lesson-07-serial.md)

**What makes the guest run?** A vCPU starts at the entry point from Lesson 5. KVM hands control back to the VMM whenever an operation needs its attention.

## 6.1 Run the greeting

The `run` command loads the image into guest RAM and starts the vCPU at the image's entry point. After the [build](../README.md#build-and-run), run the guest and its live KVM test from `~/mini-vmm` on the Linux host.

```sh
./build/mini-vmm run build/hello.bin
ctest --test-dir build -V -R vcpu_kvm
```

The guest prints `Hello from Mini VMM!` over COM1. The host prints `Guest halted` after it sees `KVM_EXIT_HLT`.

## 6.2 Follow the run loop

1. **Create CPU 0.** Follow the `run` command in [main.cpp](../src/main.cpp) into [Vcpu](../src/vcpu.cpp). The constructor sends `KVM_CREATE_VCPU` to the VM descriptor and maps the returned vCPU descriptor. This shared mapping carries exit details and I/O bytes. Guest RAM still holds the program.
2. **Set the entry point once.** On the fresh x86 vCPU, `setup_real_mode` sets the code segment base and selector to zero and points the instruction pointer at the loader's entry point, `0x1000`.
3. **Enter the guest once.** [Vcpu::run_once](../src/vcpu.h) issues one blocking `KVM_RUN` on the main thread. It returns a pointer to the exit data, valid until the next run, or `nullptr` if interrupted. One call can execute many instructions.
4. **Decide when to resume.** `run_until_halt` retries interruptions, passes port I/O to [io_handle_exit](../src/io.cpp), and reenters KVM to finish each transfer. It treats a halt as completion for this guest and reports unexpected exits as errors.

## 6.3 Trace the exits

```sh
strace -e trace=ioctl ./build/mini-vmm run build/hello.bin
```

**Lesson 6 checkpoint.** For this guest, expect 22 serial writes including carriage return and newline, then one halt. The [live test](../src/vcpu_test.cpp) handles the first byte separately, resumes through the loop and compares the complete output. CTest skips it when `/dev/kvm` is inaccessible and limits it to 10 seconds.
