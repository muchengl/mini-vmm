#pragma once

#include <stddef.h>

struct kvm_run;
class SerialConsole;

enum class IoCommand {
    // KVM system descriptor (/dev/kvm)
    GetApiVersion,       // Return the KVM API version supported by the host kernel.
    CheckExtension,      // Query a KVM capability, such as support for userspace RAM.
    GetVcpuMmapSize,     // Return the size in bytes of each vCPU's shared kvm_run mapping.
    CreateVm,            // Create an empty VM and return its file descriptor.

    // VM descriptor
    SetUserMemoryRegion, // Map a range of guest physical addresses to RAM in our process.
    SetTssAddr,          // Set the guest physical address of the x86 task state segment (TSS).
    CreateVcpu,          // Add a virtual CPU to this VM and return its file descriptor.

    // vCPU descriptor
    GetSregs,            // Read special registers, including segment and control registers.
    SetSregs,            // Write special registers, such as the code segment (CS).
    SetRegs,             // Set general-purpose registers, the instruction pointer (RIP) and flags.
    Run,                 // Start or resume the guest until KVM returns control to the VMM.
};

// Host I/O. Open and control report failures with std::system_error.
// The caller owns the returned descriptor and closes it exactly once.
int io_open_device(const char* path);
void io_close(int fd) noexcept;
int io_control(int fd, IoCommand command, unsigned long argument = 0);

// Guest port I/O. The caller owns the mapping and the COM1 console.
enum io_result {
    IO_HANDLED,
    IO_UNSUPPORTED,
    IO_INVALID,
    IO_OUTPUT_ERROR,
};

// Pass the full vCPU mapping size, including the I/O payload after kvm_run.
// Resume the vCPU only after the device has handled the request.
io_result io_handle_exit(kvm_run* run, size_t mapping_size, SerialConsole& serial);
