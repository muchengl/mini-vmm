#include <fcntl.h>
#include <linux/kvm.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <cstdio>
#include <iostream>

int main()
{
    // This descriptor represents KVM itself. Each VM gets its own descriptor.
    const int kvm_fd = ::open("/dev/kvm", O_RDWR);
    if (kvm_fd == -1) {
        std::perror("open /dev/kvm");
        return 1;
    }

    // This ioctl returns the API version directly.
    const int version = ::ioctl(kvm_fd, KVM_GET_API_VERSION, 0);
    if (version == -1) {
        std::perror("ioctl KVM_GET_API_VERSION");
        ::close(kvm_fd);
        return 1;
    }

    if (::close(kvm_fd) == -1) {
        std::perror("close /dev/kvm");
        return 1;
    }

    std::cout << "KVM API version: " << version << '\n';
    if (version != KVM_API_VERSION) {
        std::cerr << "Expected KVM API version " << KVM_API_VERSION << '\n';
        return 1;
    }

    return 0;
}
