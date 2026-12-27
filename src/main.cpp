#include "kvm.hpp"

#include <exception>
#include <iostream>
#include <string_view>

int main(int argc, char* argv[])
{
    constexpr std::string_view usage = "Usage: mini-vmm [version|info|--help]\n";
    const std::string_view command = argc > 1 ? argv[1] : "version";
    if (argc == 2 && command == "--help") {
        std::cout << usage
                  << "  version  Check the host KVM API version (default)\n"
                     "  info     Also report guest memory support and vCPU mapping size\n";
        return 0;
    }
    if (argc > 2 || (command != "version" && command != "info")) {
        std::cerr << usage;
        return 2;
    }

    try {
        const kvm::System system;
        const int version = system.checked_api_version();
        std::cout << "KVM API version: " << version << '\n';
        if (command == "info") {
            const bool user_memory = system.supports_user_memory();
            const auto size = system.vcpu_mmap_size();
            std::cout << "Userspace guest memory: " << (user_memory ? "supported" : "unsupported") << '\n'
                      << "vCPU shared mapping size: " << size << " bytes\n";
        }
    } catch (const std::exception& error) {
        std::cerr << "mini-vmm: " << error.what() << '\n';
        return 1;
    }
}
