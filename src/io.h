#pragma once

#include <stddef.h>
#include <stdio.h>

struct kvm_run;

enum class IoCommand {
    GetApiVersion,
    CheckExtension,
    GetVcpuMmapSize,
    CreateVm,
    SetUserMemoryRegion,
    SetTssAddr,
    CreateVcpu,
    GetSregs,
    SetSregs,
    SetRegs,
    Run,
};

// Host I/O. Open and control report failures with std::system_error.
// The caller owns the returned descriptor and closes it exactly once.
int io_open_device(const char* path);
void io_close(int fd) noexcept;
int io_control(int fd, IoCommand command, unsigned long argument = 0);

// Guest port I/O. Support byte writes to COM1 and reads of its line status.
// The caller owns the mapping and output stream.
enum io_result {
    IO_HANDLED,
    IO_UNSUPPORTED,
    IO_INVALID,
    IO_OUTPUT_ERROR,
};

// Pass the full vCPU mapping size, including the I/O payload after kvm_run.
// Resume the vCPU only after the device has handled the request.
io_result io_handle_exit(kvm_run* run, size_t mapping_size, FILE* serial_out);
