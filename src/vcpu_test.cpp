#include "io.h"
#include "kvm.hpp"
#include "loader.h"
#include "serial.h"
#include "vcpu.h"
#include "vm.h"

#include <linux/kvm.h>
#include <unistd.h>

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>

int main(int argc, char* argv[])
{
    if (::access("/dev/kvm", R_OK | W_OK) != 0) {
        std::cout << "Skipping live test: /dev/kvm unavailable\n";
        return 77;
    }

    try {
        if (argc != 2) {
            throw std::runtime_error("Usage: vcpu_test <hello.bin>");
        }
        const kvm::System system;
        system.checked_api_version();
        kvm::Vm vm(system);
        auto& ram = vm.add_ram(128 * 1024 * 1024);
        const auto image = kvm::load_raw_image(argv[1], ram, RAW_LOAD_ADDRESS);
        kvm::Vcpu cpu(system, vm);
        cpu.setup_real_mode(image.entry_point);

        // Stop at the first OUT and handle it ourselves. The loop must resume from here.
        std::unique_ptr<FILE, int (*)(FILE*)> output(tmpfile(), fclose);
        if (!output) {
            throw std::runtime_error("Cannot capture guest output");
        }
        SerialConsole serial(-1, output.get());
        auto* run = cpu.run_once();
        if (!run || run->exit_reason != KVM_EXIT_IO || run->io.direction != KVM_EXIT_IO_OUT ||
            run->io.port != 0x3f8 || run->io.size != 1 || run->io.count != 1) {
            throw std::runtime_error("Expected one byte to COM1 on the first exit");
        }
        if (io_handle_exit(run, cpu.mapping_size(), serial) != IO_HANDLED) {
            throw std::runtime_error("Could not handle the first byte");
        }
        kvm::run_until_halt(cpu, serial);

        constexpr std::string_view expected = "Hello from Mini VMM!\r\n";
        rewind(output.get());
        char bytes[expected.size() + 1];
        const auto count = fread(bytes, 1, sizeof(bytes), output.get());
        if (ferror(output.get()) || std::string_view(bytes, count) != expected) {
            throw std::runtime_error("Unexpected serial output");
        }
        std::cout << "Verified first COM1 exit, all " << count << " serial bytes and HLT\n";
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
