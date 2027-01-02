#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace kvm {

class GuestMemory;

enum class ImageFormat { Raw, BzImage };

struct ImageInfo {
    ImageFormat format;
    std::uint64_t load_address;
    std::uint64_t entry_point;
    std::size_t image_size;
};

ImageInfo load_raw_image(const std::string& path, GuestMemory& ram, std::uint64_t load_address);

struct LinuxImageInfo {
    ImageInfo image;
    std::string release;
    std::uint16_t protocol;
    std::size_t setup_size;
    std::uint64_t init_address;
    std::uint32_t init_size;
    std::uint32_t kernel_info_offset; // Relative to the protected-mode code, zero if absent.
};

// Probing only needs the first 0x208 bytes. Inspection validates the full image.
std::uint16_t linux_boot_protocol(std::span<const std::uint8_t> header);
LinuxImageInfo inspect_linux_image(std::span<const std::uint8_t> file);

// The next lesson will put kernel.image.entry_point in EIP and params_address in ESI.
struct LinuxBootInfo {
    static constexpr char command_line[] = "console=ttyS0";

    LinuxImageInfo kernel;
    std::uint32_t params_address;
    std::uint32_t command_line_address;
    std::uint64_t initramfs_address;
    std::size_t initramfs_capacity;
};

LinuxBootInfo prepare_linux_kernel(std::span<const std::uint8_t> file, GuestMemory& ram);
LinuxBootInfo prepare_linux_kernel(const std::string& path, GuestMemory& ram);

} // namespace kvm
