#include "vcpu.h"
#include "io.h"
#include "kvm.hpp"
#include "vm.h"

#include <linux/kvm.h>
#include <sys/mman.h>

#include <cerrno>
#include <stdexcept>
#include <string>
#include <system_error>

namespace kvm {

Vcpu::Vcpu(const System& system, const Vm& vm)
    : mapping_size_(system.vcpu_mmap_size())
{
    if (mapping_size_ < sizeof(kvm_run)) {
        throw std::runtime_error("KVM vCPU mapping is too small");
    }

    // Intel KVM needs three pages below 4 GiB, outside our 128 MiB of RAM.
    constexpr unsigned long tss_address = 0xfffbd000;
    io_control(vm.fd_, IoCommand::SetTssAddr, tss_address);
    fd_ = io_control(vm.fd_, IoCommand::CreateVcpu, 0);

    // KVM writes exit details and I/O payloads into this shared mapping.
    void* mapping = ::mmap(nullptr, mapping_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (mapping == MAP_FAILED) {
        const int error = errno;
        io_close(fd_);
        throw std::system_error(error, std::generic_category(), "mmap vCPU");
    }
    run_ = static_cast<kvm_run*>(mapping);
}

Vcpu::~Vcpu()
{
    ::munmap(run_, mapping_size_);
    io_close(fd_);
}

void Vcpu::setup_real_mode(std::uint64_t entry_point)
{
    if (entry_point > 0xffff) {
        throw std::out_of_range("Entry point exceeds the 16-bit code segment");
    }

    // Keep the reset CPU's real-mode defaults, but start at CS:IP = 0:entry_point.
    kvm_sregs segments{};
    io_control(fd_, IoCommand::GetSregs, reinterpret_cast<unsigned long>(&segments));
    segments.cs.selector = 0;
    segments.cs.base = 0;
    io_control(fd_, IoCommand::SetSregs, reinterpret_cast<unsigned long>(&segments));

    kvm_regs regs{};
    regs.rip = entry_point;
    regs.rflags = 0x2; // Bit 1 is always set on x86.
    io_control(fd_, IoCommand::SetRegs, reinterpret_cast<unsigned long>(&regs));
}

kvm_run* Vcpu::run_once()
{
    try {
        io_control(fd_, IoCommand::Run);
    } catch (const std::system_error& error) {
        if (error.code() == std::errc::interrupted) {
            return nullptr; // No valid exit_reason for an interrupted ioctl.
        }
        throw;
    }
    return run_;
}

static void handle_io(kvm_run* run, std::size_t mapping_size, std::FILE* serial_out)
{
    switch (io_handle_exit(run, mapping_size, serial_out)) {
    case IO_HANDLED:
        return;
    case IO_UNSUPPORTED:
        throw std::runtime_error("Unsupported guest I/O on port " + std::to_string(run->io.port));
    case IO_OUTPUT_ERROR:
        throw std::runtime_error("Failed to write guest serial output");
    case IO_INVALID:
        throw std::runtime_error("Invalid KVM I/O payload");
    }
}

void run_until_halt(Vcpu& cpu, std::FILE* serial_out)
{
    for (;;) {
        auto* run = cpu.run_once();
        if (!run) {
            continue;
        }

        switch (run->exit_reason) {
        case KVM_EXIT_IO:
            handle_io(run, cpu.mapping_size(), serial_out);
            continue; // KVM completes the I/O instruction on the next entry.
        case KVM_EXIT_HLT:
            return;
        case KVM_EXIT_FAIL_ENTRY:
            throw std::runtime_error("Guest entry failed with hardware reason " +
                                     std::to_string(run->fail_entry.hardware_entry_failure_reason));
        default:
            throw std::runtime_error("Unexpected KVM exit " + std::to_string(run->exit_reason));
        }
    }
}

} // namespace kvm
