#include "kvm.hpp"

#include <fcntl.h>
#include <linux/kvm.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cerrno>
#include <stdexcept>
#include <string>
#include <system_error>

namespace kvm {

System::System() : fd_(::open("/dev/kvm", O_RDWR | O_CLOEXEC))
{
    if (fd_ == -1) {
        throw std::system_error(errno, std::generic_category(), "open /dev/kvm");
    }
}

System::~System()
{
    ::close(fd_);
}

// These system queries return their answer directly. Zero can be a valid answer.
int System::query(unsigned long request, const char* name, unsigned long argument) const
{
    const int result = ::ioctl(fd_, request, argument);
    if (result == -1) {
        throw std::system_error(errno, std::generic_category(), name);
    }
    return result;
}

int System::checked_api_version() const
{
    const int version = query(KVM_GET_API_VERSION, "KVM_GET_API_VERSION");
    if (version != KVM_API_VERSION) {
        throw std::runtime_error("Expected KVM API version " + std::to_string(KVM_API_VERSION)
                                 + ", got " + std::to_string(version));
    }
    return version;
}

bool System::supports_user_memory() const
{
    return query(KVM_CHECK_EXTENSION, "KVM_CHECK_EXTENSION", KVM_CAP_USER_MEMORY) > 0;
}

std::size_t System::vcpu_mmap_size() const
{
    return query(KVM_GET_VCPU_MMAP_SIZE, "KVM_GET_VCPU_MMAP_SIZE");
}

} // namespace kvm
