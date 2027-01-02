#include "loader.h"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string_view>

namespace kvm {
namespace {

using Bytes = std::span<const std::uint8_t>;
constexpr std::uint64_t one_mib = 1 << 20;

// Read a little-endian integer. The offset is the zero-based index of the
// first byte in the supplied view. The width is the number of bytes to read.
// The caller must ensure the field fits and the width is at most 8.
// The first byte holds the lowest 8 bits. Each successive byte belongs 8 bits
// farther left. For example, field(file, 0x206, 2) reads the protocol version.
//
//   i   byte read          shift       contribution    value after OR
//   0   file[0x206] = 0x0f   0 bits       0x000f           0x000f
//   1   file[0x207] = 0x02   8 bits       0x0200           0x020f
std::uint64_t field(Bytes header, std::size_t offset, std::size_t width)
{
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < width; ++i) {
        // Widen before shifting so even the eighth byte can move left 56 bits.
        // OR keeps the bytes already in place and adds the new byte's bits.
        value |= std::uint64_t{header[offset + i]} << (8 * i);
    }
    return value;
}

std::string kernel_release(Bytes setup)
{
    const auto pointer = field(setup, 0x20e, 2);
    if (pointer == 0) {
        return "unknown";
    }
    const auto offset = 0x200 + pointer;
    if (offset >= setup.size()) {
        throw std::runtime_error("Kernel version pointer exceeds setup area");
    }
    const std::string_view text(reinterpret_cast<const char*>(setup.data() + offset),
                                setup.size() - offset);
    const auto end = text.find('\0');
    if (end == text.npos) {
        throw std::runtime_error("Unterminated Linux version string");
    }
    const auto release = text.substr(0, end).substr(0, text.find(' '));
    if (release.empty() || !std::ranges::all_of(release, [](unsigned char c) {
            return c >= 0x21 && c <= 0x7e;
        })) {
        throw std::runtime_error("Invalid Linux release string");
    }
    return std::string(release);
}

} // namespace

// The Linux x86 boot protocol fixes these byte offsets from the start of the
// bzImage file. Compare this excerpt from our Linux 6.6.93 image with the
// setup header table at https://docs.kernel.org/6.6/arch/x86/boot.html
//
//   Offset (hex)   1fe 1ff   200 201   202 203 204 205   206 207
//   File bytes      55  aa    eb  6a    48  64  72  53    0f  02
//   Meaning        boot flag   jump      H   d   r   S   minor major
//
// The last byte we need is at index 0x207, so the file must contain at
// least 0x208 bytes. Check both signatures before interpreting the version.
std::uint16_t linux_boot_protocol(Bytes file)
{
    if (file.size() < 0x208) {
        throw std::runtime_error("Truncated Linux boot header");
    }
    if (field(file, 0x1fe, 2) != 0xaa55 || field(file, 0x202, 4) != 0x53726448) {
        throw std::runtime_error("Invalid boot signature or missing HdrS");
    }
    // field() combines 0f 02 into 0x020f. The high byte is the major version
    // (0x02 = 2) and the low byte is the minor version (0x0f = 15), giving 2.15.
    return static_cast<std::uint16_t>(field(file, 0x206, 2));
}

namespace {

void validate_kernel_info(Bytes code, std::uint32_t offset)
{
    // The optional kernel_info block is relative to startup_32.
    if (offset == 0) {
        return;
    }
    if (offset >= code.size() || code.size() - offset < 12) {
        throw std::runtime_error("kernel_info exceeds protected-mode kernel");
    }
    const auto block = code.subspan(offset);
    const auto fixed = field(block, 4, 4);
    const auto total = field(block, 8, 4);
    if (field(block, 0, 4) != 0x506f544c || fixed < 12 || fixed > total || total > block.size()) {
        throw std::runtime_error("Invalid kernel_info signature (LToP) or size");
    }
}

// The x86 boot protocol is the agreement between Linux and its loader. Linux
// describes its image in a little-endian setup header. The loader uses that
// header to place the kernel. Before entering Linux, the loader must also
// describe the machine in boot_params (memory map, command line, etc.) and
// prepare the CPU. This function computes only the memory layout.
//
// Follow the OpenWrt Linux 6.6.93 bzImage from Lesson 8. The release string
// identifies the build. The bytes 0f 02 at 0x206 select protocol 2.15.
//
//   File offset   Contents
//   0x00000000    Boot sector
//   0x000001f1      Setup header begins inside the boot sector
//   0x00000200    Setup sectors (the header continues through 0x26b)
//   0x00004000    startup_32, decompressor and compressed kernel
//   0x0057c400    End of file
//
// We enter through the 32-bit startup code of this 64-bit kernel, so we skip
// the 16-bit setup code. The first byte to copy follows one boot sector and
// setup_sects additional sectors. Here (1 + 31) * 512 = 0x4000. The header's
// syssize gives the copy length in 16-byte units, here 358464 * 16 bytes.
//
// Where does that first byte go? This kernel is relocatable. Its preferred
// address (16 MiB) satisfies kernel_alignment, so we choose it over the
// default 1 MiB code32_start. For 32-bit entry, execution begins at the
// first copied byte. Later, boot_params must reflect the chosen code32_start.
//
//   LinuxImageInfo returned for this file
//     image.format        = ImageFormat::BzImage
//     image.load_address  = 0x01000000    guest physical destination
//     image.entry_point   = 0x01000000    future instruction pointer
//     image.image_size    = 5735424       bytes to copy
//     release             = "6.6.93"
//     protocol            = 0x020f
//     setup_size          = 0x4000        file offset of startup_32
//     init_address        = 0x01000000    start of early runtime memory
//     init_size           = 27414528      bytes needed during initialization
//     kernel_info_offset  = 0x00576c78    relative to startup_32
//
// The same kernel_info block appears at file offset 0x0057ac78 (setup_size
// plus kernel_info_offset) and guest address 0x01576c78 (load_address plus
// kernel_info_offset).
//
// load_linux_image checks both guest ranges before writing. The copy occupies
// [0x01000000, 0x01578400). Linux needs [0x01000000, 0x02a25000) for early
// initialization, including decompression. These ranges overlap, so adding
// image_size to init_size would count the copied region twice.
LinuxImageInfo parse_2_15(Bytes file, std::uint16_t protocol)
{
    // The 2.15 header includes kernel_info_offset through byte 0x26b.
    const std::size_t header_end = 0x202 + file[0x201];
    if (header_end < 0x26c || header_end > file.size()) {
        throw std::runtime_error("Truncated Linux setup header");
    }
    if (!(file[0x211] & 1)) {
        throw std::runtime_error("Expected a bzImage with LOADED_HIGH set");
    }
    if (!(field(file, 0x236, 2) & 1)) {
        throw std::runtime_error("Expected XLF_KERNEL_64 for an x86-64 kernel");
    }

    const std::size_t sectors = file[0x1f1] ? file[0x1f1] : 4;
    const auto setup_size = (1 + sectors) * 512;
    const auto image_size = field(file, 0x1f4, 4) * 16; // syssize counts 16-byte units.
    if (setup_size >= file.size() || !image_size || image_size > file.size() - setup_size) {
        throw std::runtime_error("Missing or truncated protected-mode kernel");
    }
    const auto info_offset = static_cast<std::uint32_t>(field(file, 0x268, 4));
    validate_kernel_info(file.subspan(setup_size, image_size), info_offset);

    const auto preferred = field(file, 0x258, 8);
    const auto init_size = static_cast<std::uint32_t>(field(file, 0x260, 4));
    if (!init_size) {
        throw std::runtime_error("Missing kernel initialization size");
    }
    // A fixed kernel starts at 1 MiB and moves itself to its runtime address.
    auto address = one_mib;
    auto runtime = preferred;
    if (file[0x234]) {
        const auto alignment = field(file, 0x230, 4);
        if (!std::has_single_bit(alignment)) {
            throw std::runtime_error("Invalid kernel alignment");
        }
        address = preferred ? preferred : std::max(one_mib, alignment);
        if (address % alignment != 0) {
            throw std::runtime_error("Misaligned preferred kernel address");
        }
        runtime = address;
    }
    if (runtime < one_mib) {
        throw std::runtime_error("Kernel initialization would overlap low memory");
    }
    return {.image = {ImageFormat::BzImage, address, address, image_size},
            .release = kernel_release(file.first(setup_size)),
            .protocol = protocol,
            .setup_size = setup_size,
            .init_address = runtime,
            .init_size = init_size,
            .kernel_info_offset = info_offset};
}

} // namespace

LinuxImageInfo inspect_linux_image(Bytes file)
{
    const auto protocol = linux_boot_protocol(file);
    switch (protocol) {
    case 0x020f:
        return parse_2_15(file, protocol);
    default:
        const auto minor = protocol & 0xff;
        throw std::runtime_error("Unsupported Linux boot protocol " +
            std::to_string(protocol >> 8) + "." + (minor < 10 ? "0" : "") +
            std::to_string(minor) + " (expected 2.15)");
    }
}

} // namespace kvm
