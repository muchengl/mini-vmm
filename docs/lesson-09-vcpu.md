# Lesson 9 — Configure the vCPU for Linux

[Previous lesson · Prepare guest memory](lesson-08-linux-loader.md) · [All lessons](../README.md#lessons) · [Roadmap](roadmap.md#from-a-loaded-kernel-to-a-shell)

**How does the CPU know where Linux starts and where to find its boot parameters?** The VMM supplies two addresses before the first `KVM_RUN`. The instruction pointer tells the CPU where to fetch code. A second register tells that code where to find the machine description.

This tutorial describes the design for Lesson 9. You can inspect the memory layout with the existing `load-linux` command. The C++ examples for Linux CPU setup are proposed interfaces.

## Start with the two addresses from Lesson 8

On the Linux lab host, run the following from `~/mini-vmm` after the [remote build](../README.md#build-and-run).

```sh
./scripts/linux-image.py
./build/mini-vmm load-linux images/openwrt-24.10.2-x86-64/bzImage
```

Find the lines for the 32-bit entry point and `boot_params`. For our Linux 6.6.93 image, the planned handoff looks like this.

```text
vCPU at entry                 Guest physical memory

EIP = 0x01000000  ─────────►  startup_32
                              fc fa 8d a6 ...   first instructions

ESI = 0x00007000  ─────────►  boot_params
                              ├─ E820 table     memory map
                              └─ cmd_line_ptr   0x00020000
                                                    │
                                                    ▼
                                             "console=ttyS0"
```

The command exits after preparing RAM. A future Linux run command will need to prepare memory and start the CPU **in the same VM**. It will get both addresses from [`LinuxBootInfo`](../src/loader.h), so a different kernel placement can change the entry point without changing the CPU setup code.

## Why start a 64-bit kernel in 32-bit mode?

In [Lesson 6](lesson-06-vcpu.md), `hello.bin` ran in 16-bit real mode at `0x1000`. Our [`setup_real_mode()`](../src/vcpu.cpp) sets the code segment base to zero and rejects entry points above `0xffff`. The Linux entry point is at 16 MiB, and the instructions there expect a CPU already in 32-bit protected mode.

Our x86-64 kernel provides a 32-bit entry path. Starting there lets Linux build its early page tables and switch to 64-bit execution itself. You can follow that transition from [`startup_32` to `startup_64`](https://github.com/torvalds/linux/blob/v6.6/arch/x86/boot/compressed/head_64.S#L75-L268).

```text
Mini VMM     Prepare RAM → Create vCPU → Configure 32-bit state → KVM_RUN
                                                                     │
Linux        startup_32 ◄────────────────────────────────────────────┘
                 └─► Set up paging → Enter 64-bit mode → Decompress kernel
```

The following four steps prepare the CPU. Step 9.5 is where execution begins.

## 9.1 Choose the CPU features Linux can see

Linux uses the x86 `CPUID` instruction to discover features such as support for 64-bit execution, also called long mode. The VMM controls the answers the guest receives.

1. Ask KVM for supported features with `KVM_GET_SUPPORTED_CPUID` on the **system descriptor**.
2. Select features that our VM can provide. Keep long mode available. For example, x2APIC needs a virtual interrupt controller that our current VM has yet to configure.
3. Install the selected answers with `KVM_SET_CPUID2` on the **vCPU descriptor**.

This distinction matters throughout the lesson. CPUID tells Linux what the CPU *can do*. Control registers determine which mode the CPU *is using now*. The [KVM API](https://docs.kernel.org/virt/kvm/api.html) explains the requirements for individual features.

## 9.2 Give code and data a flat address space

In protected mode, segment registers select entries in the **Global Descriptor Table (GDT)**. A descriptor tells the CPU where a segment begins, how far it extends and what access it permits.

We will write a small GDT into an unused part of guest RAM. The [Linux 32-bit boot protocol](https://docs.kernel.org/6.6/arch/x86/boot.html#bit-boot-protocol) specifies the two selectors Linux expects.

| Selector | Used by | Segment |
| --- | --- | --- |
| `0x00` | None | Null descriptor |
| `0x08` | None | Unused slot |
| `0x10` | `CS` | 32-bit code, executable and readable |
| `0x18` | `DS`, `ES`, `SS` | Data, readable and writable |

Both active segments start at zero and span 4 GiB. This is what *flat* means here. The segment limit describes the address range the CPU can use. Our VM still has only 128 MiB of RAM.

## 9.3 Enter protected mode with paging disabled

Read the special registers with `KVM_GET_SREGS`. Set the GDT base and limit, then set the active segment selectors **and** their cached bases, limits and permissions to match the descriptors. KVM lets us supply that state directly.

Two bits in control register `CR0` matter for the handoff.

| Bit | Initial value | Effect |
| --- | --- | --- |
| `PE` (bit 0) | 1 | Enable protected mode |
| `PG` (bit 31) | 0 | Leave guest paging disabled |

Write the result with `KVM_SET_SREGS`. Now trace the first instruction fetch. The code segment base is zero, so adding `EIP` gives `0x01000000`. With guest paging disabled, this is the guest physical address where Lesson 8 placed the kernel.

## 9.4 Set the initial registers

The [loader](../src/linux_boot.cpp) has already done the address calculations. The proposed register setup simply transfers its results to the vCPU.

```cpp
kvm_regs regs{};
regs.rip = boot.kernel.image.entry_point;
regs.rsi = boot.params_address;
regs.rflags = 0x2;
io_control(fd_, IoCommand::SetRegs, reinterpret_cast<unsigned long>(&regs));
```

KVM names the fields `rip` and `rsi`. In 32-bit mode, their low 32 bits supply `EIP` and `ESI`. Zero initialization also clears `EBP`, `EDI` and `EBX` as Linux requires. Setting flags to `0x2` preserves the required bit 1 and leaves maskable interrupts disabled.

**Check your understanding.** If the boot page moves from `0x7000` to `0x9000` while the kernel stays in place, which register changes?

<details>
<summary>Show the answer</summary>

Only `ESI` changes to `0x9000`. The CPU still fetches its first instruction at `EIP = 0x01000000`. If the command line stays at `0x20000`, the pointer stored inside the relocated boot page keeps that value.

</details>

## 9.5 Start Linux and inspect the first exit

The proposed flow reuses the [vCPU constructor and `run_once()`](../src/vcpu.cpp). Keep the real-mode path for `hello.bin` and `echo.bin`.

```cpp
auto boot = kvm::prepare_linux_kernel(path, ram);
kvm::Vcpu cpu(system, vm);
cpu.setup_linux(system, boot, ram);  // Proposed Lesson 9 method
auto* first_exit = cpu.run_once();
```

Inside `setup_linux`, the four steps would read as follows.

```cpp
configure_cpuid(system);
auto gdt = setup_gdt(ram);
setup_protected_mode(gdt);
setup_linux_registers(boot);
```

Before running, read the registers back with `KVM_GET_REGS` and `KVM_GET_SREGS`. Compare them with the two addresses above and the segment and mode settings. The [I/O wrapper](../src/io.h) already supports several of these requests. It will need entries for CPUID and general-register readback.

One `KVM_RUN` can execute many instructions. In our wrapper, a null result means the host call was interrupted. Retry it before reading an exit reason. For a completed exit, record the reason and the current instruction pointer. An I/O exit gives us a port and direction to investigate. A failed entry means we need to check the CPU configuration.

**Lesson 9 checkpoint.** Verify the register state and capture evidence of guest execution, such as a single-step trace through the first instruction. The first byte at `startup_32` is `fc` (`cld`), so stepping that instruction should advance `EIP` by one byte. There is no fixed first exit to expect during an unrestricted run.

[Lesson 10](roadmap.md#from-a-loaded-kernel-to-a-shell) will follow the kernel into device initialization and work toward the first serial boot log.
