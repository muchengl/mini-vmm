#include "kvm.hpp"
#include "loader.h"
#include "vm.h"

#include <unistd.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>

static void check(bool ok, const char* message)
{
    if (!ok) {
        throw std::runtime_error(message);
    }
}

static void verify_image(const char* path, kvm::GuestMemory& ram)
{
    // Read the assembled file independently of the loader.
    std::ifstream file(path, std::ios::binary);
    const std::vector<std::uint8_t> expected(std::istreambuf_iterator<char>{file}, {});
    check(!expected.empty(), "missing or empty test image");

    constexpr std::uint64_t base = RAW_LOAD_ADDRESS;
    const std::uint8_t marker[] = {0xa5};
    ram.write(base - 1, marker);
    ram.write(base + expected.size(), marker);

    const auto image = kvm::load_raw_image(path, ram, base);
    check(image.format == kvm::ImageFormat::Raw, "wrong image format");
    check(image.load_address == base && image.entry_point == base, "wrong image address");
    check(image.image_size == expected.size(), "wrong image size");

    std::vector<std::uint8_t> actual(expected.size());
    ram.read(base, actual);
    check(actual == expected, "guest RAM differs from the binary");
    check(ram.bytes(base - 1, 1)[0] == marker[0], "changed the byte before the image");
    check(ram.bytes(base + expected.size(), 1)[0] == marker[0], "changed the byte after the image");
    std::cout << "Verified all " << actual.size() << " bytes at 0x" << std::hex << base
              << " and both boundary bytes\n";
}

int main(int argc, char* argv[])
{
    try {
        if (argc == 3 && std::string_view(argv[2]) == "--kvm") {
            if (::access("/dev/kvm", R_OK | W_OK) != 0) {
                std::cout << "Skipping live test: /dev/kvm unavailable\n";
                return 77;
            }
            const kvm::System system;
            system.checked_api_version();
            kvm::Vm vm(system);
            verify_image(argv[1], vm.add_ram(128 * 1024 * 1024));
        } else {
            check(argc == 2, "Usage: loader_test <image> [--kvm]");
            kvm::GuestMemory ram(64 * 1024);
            verify_image(argv[1], ram);
            try {
                kvm::load_raw_image(argv[1], ram, ram.size());
                check(false, "loaded past the end of RAM");
            } catch (const std::out_of_range&) {
                // The image must fit before the first byte is written.
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
