#include "loader.h"
#include "memory.h"

#include <asm/bootparam.h>
#include <asm/e820.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace kvm {
namespace {

constexpr std::size_t mib = 1 << 20;
constexpr std::uint32_t params_address = 0x7000;
constexpr std::uint32_t command_line_address = 0x20000;
constexpr auto& command_line = LinuxBootInfo::command_line;
constexpr std::uint64_t low_ram_end = 0xa0000;
constexpr std::size_t initramfs_capacity = 16 * mib;

static_assert(sizeof(boot_params) == 4096);
static_assert(offsetof(boot_params, hdr) == 0x1f1);
static_assert(params_address + sizeof(boot_params) <= command_line_address);
static_assert(command_line_address + sizeof(command_line) <= low_ram_end);

// Keep the validated header with the loaded image for the boot page.
struct LoadedLinuxImage {
    LinuxImageInfo kernel;
    setup_header header;
    std::uint64_t initramfs_address;
};

setup_header read_setup_header(std::span<const std::uint8_t> file)
{
    // inspect_linux_image has checked the header boundaries in the file.
    constexpr auto start = offsetof(boot_params, hdr);
    const auto length = 0x202 + file[0x201] - start;
    setup_header header{};
    if (length > sizeof(header)) {
        throw std::runtime_error("Linux setup header exceeds boot_params.hdr");
    }
    std::memcpy(&header, file.data() + start, length);
    if (sizeof(command_line) - 1 > header.cmdline_size) {
        throw std::runtime_error("Linux command line exceeds kernel limit");
    }
    return header;
}

std::uint64_t choose_initramfs_address(std::size_t ram_size, std::uint32_t initrd_addr_max)
{
    if (ram_size < mib || ram_size > (1ULL << 32)) {
        throw std::runtime_error("Expected 1 MiB to 4 GiB of RAM for 32-bit Linux entry");
    }

    // The kernel gives an inclusive limit. Round the start down to a 4 KiB page.
    const auto top = std::min<std::uint64_t>(ram_size, std::uint64_t{initrd_addr_max} + 1);
    if (top < initramfs_capacity + mib) {
        throw std::runtime_error("Insufficient address space for the future initramfs");
    }
    constexpr std::uint64_t page_size = 4096;
    const auto start = top - initramfs_capacity;
    return start - start % page_size;
}

LoadedLinuxImage load_linux_image(std::span<const std::uint8_t> file, GuestMemory& ram)
{
    // Validate the whole layout before the first write, including the header
    // and command line that prepare_boot_params will use in the next step.
    const auto kernel = inspect_linux_image(file);
    const auto header = read_setup_header(file);
    const auto initramfs_address = choose_initramfs_address(ram.size(), header.initrd_addr_max);

    // The kernel and its workspace can overlap. Both must fit between the
    // low boot data and the space set aside for the future initramfs.
    const auto fits = [initramfs_address](std::uint64_t address, std::size_t size) {
        return address >= mib && address < initramfs_address && size <= initramfs_address - address;
    };
    const auto& image = kernel.image;
    if (!fits(image.load_address, image.image_size) || !fits(kernel.init_address, kernel.init_size)) {
        throw std::runtime_error("Kernel or initialization space overlaps reserved memory or exceeds RAM");
    }

    ram.write(image.load_address, file.subspan(kernel.setup_size, image.image_size));
    return {kernel, header, initramfs_address};
}

// Linux calls this 4 KiB structure the zero page. It contains the kernel's
// setup header plus information only the VMM knows about this machine.
// At 32-bit entry, Linux gets its guest address from ESI. With ESI = 0x7000,
// the kernel can read the E820 map directly at 0x7000 + 0x2d0. The field at
// 0x7000 + 0x228 holds a pointer to the command line, stored separately.
// https://docs.kernel.org/6.6/arch/x86/zero-page.html
void prepare_boot_params(const LoadedLinuxImage& loaded, GuestMemory& ram)
{
    // Copy only the setup header into a zeroed page so the sentinel stays zero.
    boot_params params{};
    params.hdr = loaded.header;
    auto& hdr = params.hdr;
    hdr.type_of_loader = 0xff; // Unassigned loader ID.
    hdr.code32_start = loaded.kernel.image.entry_point;
    hdr.cmd_line_ptr = command_line_address;
    hdr.setup_data = 0;
    hdr.ramdisk_image = 0;
    hdr.ramdisk_size = 0;

    // E820 describes physical memory. Leave the traditional PC device area
    // between 640 KiB and 1 MiB reserved. Boot data lives in usable RAM.
    params.e820_entries = 3;
    params.e820_table[0] = {0, low_ram_end, E820_RAM};
    params.e820_table[1] = {low_ram_end, mib - low_ram_end, E820_RESERVED};
    params.e820_table[2] = {mib, ram.size() - mib, E820_RAM};

    ram.write(params_address, {reinterpret_cast<const std::uint8_t*>(&params), sizeof(params)});
    ram.write(command_line_address,
              {reinterpret_cast<const std::uint8_t*>(command_line), sizeof(command_line)});
}

} // namespace

LinuxBootInfo prepare_linux_kernel(std::span<const std::uint8_t> file, GuestMemory& ram)
{
    const auto loaded = load_linux_image(file, ram);
    prepare_boot_params(loaded, ram);
    return {loaded.kernel, params_address, command_line_address, loaded.initramfs_address, initramfs_capacity};
}

LinuxBootInfo prepare_linux_kernel(const std::string& path, GuestMemory& ram)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Cannot open Linux image: " + path);
    }
    const std::streamoff size = file.tellg();
    if (size <= 0 || static_cast<std::uint64_t>(size) > ram.size()) {
        throw std::runtime_error("Invalid Linux image size or file larger than guest RAM");
    }
    std::vector<std::uint8_t> data(size);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(data.data()), size)) {
        throw std::runtime_error("Cannot read Linux image: " + path);
    }
    return prepare_linux_kernel(data, ram);
}

} // namespace kvm
