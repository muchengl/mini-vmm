#include "kvm.hpp"
#include "loader.h"
#include "vm.h"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

static void create_vm(const kvm::System& system, const char* image_path)
{
    if (!system.supports_user_memory()) {
        throw std::runtime_error("KVM does not support userspace guest memory");
    }

    constexpr std::size_t mib = 1024 * 1024;
    kvm::Vm vm(system);
    std::cout << "Created an empty VM\n";
    auto& ram = vm.add_ram(128 * mib);
    std::cout << "Registered " << ram.size() / mib << " MiB of guest RAM in slot 0\n"
              << "Guest physical addresses: 0x0 through 0x" << std::hex << ram.size() - 1
              << std::dec << '\n';

    if (image_path) {
        const auto image = kvm::load_raw_image(image_path, ram, RAW_LOAD_ADDRESS);
        std::cout << "Loaded raw image: " << image_path << " (" << image.image_size << " bytes)\n"
                  << "Load address: 0x" << std::hex << image.load_address << '\n'
                  << "Entry point: 0x" << image.entry_point << std::dec << '\n';
    }
}

int main(int argc, char* argv[])
{
    constexpr std::string_view usage = "Usage: mini-vmm [version|info|create|load <file>|--help]\n";
    const std::string_view command = argc > 1 ? argv[1] : "version";
    if (argc == 2 && command == "--help") {
        std::cout << usage
                  << "  version  Check the host KVM API version (default)\n"
                     "  info     Also report guest memory support and vCPU mapping size\n"
                     "  create   Create a temporary VM with 128 MiB of RAM, then release it\n"
                     "  load     Load a raw binary into the temporary VM without executing it\n";
        return 0;
    }
    const bool standalone = argc <= 2 && (command == "version" || command == "info" || command == "create");
    const bool load = command == "load" && argc == 3;
    if (!standalone && !load) {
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
        } else if (command == "create" || load) {
            create_vm(system, load ? argv[2] : nullptr);
        }
    } catch (const std::exception& error) {
        std::cerr << "mini-vmm: " << error.what() << '\n';
        return 1;
    }
}
