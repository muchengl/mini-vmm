#include "kvm.hpp"
#include "loader.h"
#include "serial.h"
#include "vcpu.h"
#include "vm.h"

#include <unistd.h>

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

static kvm::GuestMemory& register_ram(kvm::Vm& vm)
{
    constexpr std::size_t mib = 1024 * 1024;
    auto& ram = vm.add_ram(128 * mib);
    std::cout << "Registered " << ram.size() / mib << " MiB of guest RAM in slot 0\n"
              << "Guest physical addresses: 0x0 through 0x" << std::hex << ram.size() - 1
              << std::dec << '\n';
    return ram;
}

int main(int argc, char* argv[])
{
    constexpr std::string_view usage = "Usage: mini-vmm [version|info|create|run <file>|--help]\n";
    const std::string_view command = argc > 1 ? argv[1] : "version";
    if (argc == 2 && command == "--help") {
        std::cout << usage
                  << "  version  Check the host KVM API version (default)\n"
                     "  info     Also report guest memory support and vCPU mapping size\n"
                     "  create   Create a temporary VM with 128 MiB of RAM, then release it\n"
                     "  run      Load a 16-bit raw binary and execute it until it halts\n";
        return 0;
    }
    const bool valid = (argc <= 2 && (command == "version" || command == "info" || command == "create")) ||
                       (argc == 3 && command == "run");
    if (!valid) {
        std::cerr << usage;
        return 2;
    }

    try {
        const kvm::System system;
        const int version = system.checked_api_version();
        std::cout << "KVM API version: " << version << '\n';
        if (command == "version") {
            return 0;
        }
        if (command == "info") {
            const bool user_memory = system.supports_user_memory();
            const auto size = system.vcpu_mmap_size();
            std::cout << "Userspace guest memory: " << (user_memory ? "supported" : "unsupported") << '\n'
                      << "vCPU shared mapping size: " << size << " bytes\n";
            return 0;
        }

        if (!system.supports_user_memory()) {
            throw std::runtime_error("KVM does not support userspace guest memory");
        }
        kvm::Vm vm(system);
        std::cout << "Created an empty VM\n";
        auto& ram = register_ram(vm);
        if (command == "create") {
            return 0;
        }

        const auto image = kvm::load_raw_image(argv[2], ram, RAW_LOAD_ADDRESS);
        std::cout << "Loaded raw image: " << argv[2] << " (" << image.image_size << " bytes)\n"
                  << "Load address: 0x" << std::hex << image.load_address << '\n'
                  << "Entry point: 0x" << image.entry_point << std::dec << '\n';

        kvm::Vcpu cpu(system, vm);
        cpu.setup_real_mode(image.entry_point);
        SerialConsole serial(STDIN_FILENO, stdout);
        kvm::run_until_halt(cpu, serial);
        std::cout << "Guest halted\n";
    } catch (const std::exception& error) {
        std::cerr << "mini-vmm: " << error.what() << '\n';
        return 1;
    }
}
