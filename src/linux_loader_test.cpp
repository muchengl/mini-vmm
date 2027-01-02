#include "kvm.hpp"
#include "loader.h"
#include "vm.h"

#include <asm/bootparam.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string_view>
#include <vector>

using Bytes = std::vector<std::uint8_t>;
constexpr std::size_t mib = 1 << 20;

static void check(bool ok, const char* message)
{
    if (!ok) {
        throw std::runtime_error(message);
    }
}

static Bytes fixture()
{
    // Zero setup_sects means four setup sectors plus the boot sector.
    Bytes data(5 * 512 + 16);
    data[0x1f4] = 1; // One 16-byte unit of protected-mode code.
    data[0x1fe] = 0x55;
    data[0x1ff] = 0xaa;
    data[0x200] = 0xeb;
    data[0x201] = 0x6a;
    std::ranges::copy(std::string_view("HdrS"), data.begin() + 0x202);
    data[0x206] = 0x0f;
    data[0x207] = 2;
    data[0x20f] = 1; // Version string at 0x200 + 0x100.
    std::ranges::copy(std::string_view("5.15-test build"), data.begin() + 0x300);
    data[0x211] = 1;
    data[0x216] = 0x10; // Standard entry at 1 MiB.
    data[0x22f] = 0x7f; // initrd_addr_max above the end of guest RAM.
    data[0x232] = 0x20; // 2 MiB alignment.
    data[0x234] = 1;
    data[0x236] = 1;
    data[0x238] = 13; // Exactly enough for console=ttyS0, excluding the NUL.
    data[0x25a] = 0x40; // Preferred address of 4 MiB.
    data[0x262] = 0x20; // 2 MiB initialization space.
    data[5 * 512] = 0xfc;
    return data;
}

static void check_boot_data(const kvm::LinuxBootInfo& boot, kvm::GuestMemory& ram)
{
    check(boot.params_address == 0x7000 && boot.command_line_address == 0x20000,
          "wrong low-memory layout");
    // Check the guest-visible offsets independently of the host's struct layout.
    constexpr std::uint8_t pointer[] = {0x00, 0x00, 0x02, 0x00}; // 0x20000, little-endian.
    check(std::ranges::equal(ram.bytes(0x7228, 4), pointer), "wrong command line pointer bytes");
    constexpr std::uint8_t first_entry[] = {
        0, 0, 0, 0, 0, 0, 0, 0,       // Physical address 0.
        0, 0, 0x0a, 0, 0, 0, 0, 0,    // 640 KiB.
        1, 0, 0, 0                     // Usable RAM.
    };
    check(ram.bytes(0x71e8, 1)[0] == 3 &&
          std::ranges::equal(ram.bytes(0x72d0, sizeof(first_entry)), first_entry),
          "wrong E820 count or first entry bytes");
    boot_params params{};
    ram.read(boot.params_address, {reinterpret_cast<std::uint8_t*>(&params), sizeof(params)});
    const auto& hdr = params.hdr;
    check(params.sentinel == 0 && hdr.header == 0x53726448 && hdr.version == 0x020f &&
          hdr.init_size == boot.kernel.init_size, "wrong setup header copy");
    check(hdr.type_of_loader == 0xff && hdr.code32_start == boot.kernel.image.entry_point,
          "wrong loader ID or 32-bit entry");
    constexpr char expected[] = "console=ttyS0";
    check(hdr.cmd_line_ptr == boot.command_line_address &&
          std::memcmp(ram.bytes(hdr.cmd_line_ptr, sizeof(expected)).data(), expected, sizeof(expected)) == 0,
          "wrong command line address, contents or terminator");
    check(hdr.ramdisk_image == 0 && hdr.ramdisk_size == 0 && hdr.setup_data == 0,
          "advertised absent boot data");
    check(boot.initramfs_capacity == 16 * mib && boot.initramfs_address == ram.size() - 16 * mib &&
          boot.kernel.init_address + boot.kernel.init_size <= boot.initramfs_address,
          "wrong future initramfs placement");
    const auto* map = params.e820_table;
    check(params.e820_entries == 3 &&
          map[0].addr == 0 && map[0].size == 0xa0000 && map[0].type == 1 &&
          map[1].addr == 0xa0000 && map[1].size == 0x60000 && map[1].type == 2 &&
          map[2].addr == mib && map[2].size == ram.size() - mib && map[2].type == 1,
          "wrong E820 memory map");
}

static void check_headers()
{
    kvm::GuestMemory ram(24 * mib);
    auto data = fixture();
    const auto prefix = std::span(data).first(0x208);
    check(kvm::linux_boot_protocol(prefix) == 0x020f, "wrong protocol in header prefix");
    // Poison the destination so missing zero fills or terminators are visible.
    std::ranges::fill(ram.bytes(0x7000, 4096), 0xa5);
    std::ranges::fill(ram.bytes(0x20000, 15), 0xa5);
    data[0x1ef] = 0xff;
    data[0x218] = data[0x21c] = data[0x250] = 1;
    const auto boot = kvm::prepare_linux_kernel(data, ram);
    check_boot_data(boot, ram);
    check(ram.bytes(0x20000 + 14, 1)[0] == 0xa5, "wrote beyond command line");
    const auto& info = boot.kernel;
    check(info.protocol == 0x020f && info.release == "5.15-test", "wrong version");
    check(info.setup_size == 2560 && info.image.image_size == 16, "wrong kernel size");
    check(info.image.entry_point == 4 * mib && ram.bytes(4 * mib, 1)[0] == 0xfc,
          "wrong relocated kernel entry");
    // An inclusive limit of 23 MiB + 99 leaves a page-aligned start at 7 MiB.
    auto limited = fixture();
    limited[0x22c] = 99;
    limited[0x22e] = 0x70;
    limited[0x22f] = 0x01;
    check(kvm::prepare_linux_kernel(limited, ram).initramfs_address == 7 * mib,
          "wrong initramfs alignment below the kernel limit");

    data[0x234] = 0;
    data[0x20f] = 0;
    auto fixed = kvm::prepare_linux_kernel(data, ram).kernel;
    check(fixed.release == "unknown" && fixed.image.entry_point == mib &&
          fixed.init_address == 4 * mib, "wrong fixed kernel layout");

    auto reject = [&](Bytes bad) {
        ram.bytes(4 * mib, 1)[0] = 0xa5;
        ram.bytes(0x7000, 1)[0] = 0xa5;
        ram.bytes(0x20000, 1)[0] = 0xa5;
        try {
            kvm::prepare_linux_kernel(bad, ram);
        } catch (const std::runtime_error&) {
            check(ram.bytes(4 * mib, 1)[0] == 0xa5 && ram.bytes(0x7000, 1)[0] == 0xa5 &&
                  ram.bytes(0x20000, 1)[0] == 0xa5, "rejected image modified RAM");
            return;
        }
        throw std::runtime_error("accepted malformed image");
    };
    reject(Bytes(0x207));
    data = fixture();
    data.pop_back();
    reject(data);
    auto corrupt = [&](std::size_t offset, std::uint8_t value) {
        auto bad = fixture();
        bad[offset] = value;
        reject(bad);
    };
    corrupt(0x1ff, 0);
    corrupt(0x202, 0);
    corrupt(0x201, 1);
    corrupt(0x201, 0x62); // A 2.15 header must include kernel_info_offset.
    // Detection still works for images that have no loader.
    for (int minor : {10, 11, 12, 13, 14, 16}) {
        auto other = fixture();
        other[0x206] = minor;
        check(kvm::linux_boot_protocol(other) == 0x200 + minor, "wrong detected version");
        reject(other);
    }
    corrupt(0x207, 3);
    corrupt(0x20f, 0xff);
    corrupt(0x211, 0);
    corrupt(0x22f, 0); // No space below initrd_addr_max.
    corrupt(0x238, 12); // Command line too long for this kernel.
    corrupt(0x236, 0);
    corrupt(0x232, 0x30);
    corrupt(0x258, 1);
    corrupt(0x25f, 0xff);
    corrupt(0x262, 0x50); // Initialization overlaps the future initramfs at 8 MiB.
    corrupt(0x263, 2); // Initialization exceeds RAM.
    corrupt(0x268, 16); // Offset at the end of the protected-mode code.
    corrupt(0x268, 1); // In bounds, but no LToP signature.

    data = fixture();
    data[0x268] = 4;
    std::ranges::copy(std::string_view("LToP"), data.begin() + 5 * 512 + 4);
    data[5 * 512 + 8] = 12;
    data[5 * 512 + 12] = 12;
    check(kvm::inspect_linux_image(data).kernel_info_offset == 4, "wrong kernel_info offset");
    data[5 * 512 + 12] = 13;
    reject(data);
}

static void check_openwrt(const char* path, kvm::GuestMemory& ram)
{
    std::ifstream file(path, std::ios::binary);
    const Bytes data(std::istreambuf_iterator<char>{file}, {});
    check(data.size() == 5751808, "unexpected OpenWrt image size");
    constexpr auto base = 16 * mib;
    constexpr auto start = 0x4000;
    const auto size = data.size() - start;
    ram.bytes(base - 1, 1)[0] = 0xa5;
    ram.bytes(base + size, 1)[0] = 0x5a;
    const auto boot = kvm::prepare_linux_kernel(path, ram);
    check_boot_data(boot, ram);
    const auto& info = boot.kernel;
    check(info.release == "6.6.93" && info.protocol == 0x020f, "wrong OpenWrt versions");
    check(info.kernel_info_offset == 0x576c78, "wrong OpenWrt kernel_info offset");
    check(info.setup_size == start && info.init_size == 27414528, "wrong OpenWrt layout");
    check(info.image.entry_point == base && info.image.image_size == size, "wrong image range");
    check(std::equal(data.begin() + start, data.end(), ram.bytes(base, size).begin()),
          "guest bytes differ from kernel file");
    check(ram.bytes(base - 1, 1)[0] == 0xa5 && ram.bytes(base + size, 1)[0] == 0x5a,
          "changed bytes outside kernel");
    std::cout << "Verified " << size << " kernel bytes, both boundaries, boot_params, "
                 "E820 and the serial command line\n";
}

int main(int argc, char* argv[])
{
    try {
        if (argc == 1) {
            check_headers();
        } else if (!std::filesystem::exists(argv[1])) {
            std::cout << "Run ./scripts/linux-image.py to fetch the test kernel\n";
            return 77;
        } else if (argc == 3 && std::string_view(argv[2]) == "--kvm") {
            if (::access("/dev/kvm", R_OK | W_OK) != 0) {
                std::cout << "Skipping live test: /dev/kvm unavailable\n";
                return 77;
            }
            const kvm::System system;
            system.checked_api_version();
            kvm::Vm vm(system);
            check_openwrt(argv[1], vm.add_ram(128 * mib));
        } else {
            check(argc == 2, "Usage: linux_loader_test [image [--kvm]]");
            kvm::GuestMemory ram(128 * mib);
            check_openwrt(argv[1], ram);
        }
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
