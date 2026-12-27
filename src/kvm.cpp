#include "kvm.hpp"
#include "io.h"

#include <linux/kvm.h>

#include <stdexcept>
#include <string>

namespace kvm {

System::System() : fd_(io_open_device("/dev/kvm"))
{
}

System::~System()
{
    io_close(fd_);
}

int System::checked_api_version() const
{
    const int version = io_control(fd_, KVM_GET_API_VERSION, "KVM_GET_API_VERSION");
    if (version != KVM_API_VERSION) {
        throw std::runtime_error("Expected KVM API version " + std::to_string(KVM_API_VERSION)
                                 + ", got " + std::to_string(version));
    }
    return version;
}

bool System::supports_user_memory() const
{
    return io_control(fd_, KVM_CHECK_EXTENSION, "KVM_CHECK_EXTENSION", KVM_CAP_USER_MEMORY) > 0;
}

std::size_t System::vcpu_mmap_size() const
{
    return io_control(fd_, KVM_GET_VCPU_MMAP_SIZE, "KVM_GET_VCPU_MMAP_SIZE");
}

} // namespace kvm
