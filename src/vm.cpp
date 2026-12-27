#include "vm.h"
#include "io.h"
#include "kvm.hpp"

#include <linux/kvm.h>

#include <stdexcept>
#include <utility>

namespace kvm {

Vm::Vm(const System& system)
    : fd_(io_control(system.fd_, KVM_CREATE_VM, "KVM_CREATE_VM"))
{
}

Vm::~Vm()
{
    // Close the VM before the ram_ member releases its mapping.
    io_close(fd_);
}

GuestMemory& Vm::add_ram(std::size_t size)
{
    if (ram_) {
        throw std::logic_error("Guest RAM is already registered");
    }

    auto memory = std::make_unique<GuestMemory>(size);
    kvm_userspace_memory_region region{};
    region.slot = 0;
    region.guest_phys_addr = 0;
    region.memory_size = size;
    region.userspace_addr = reinterpret_cast<std::uintptr_t>(memory->bytes(0, size).data());
    io_control(fd_, KVM_SET_USER_MEMORY_REGION, "KVM_SET_USER_MEMORY_REGION",
               reinterpret_cast<unsigned long>(&region));

    // If registration throws, the local owner automatically unmaps the RAM.
    ram_ = std::move(memory);
    return *ram_;
}

} // namespace kvm
