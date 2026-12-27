#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace kvm {

class GuestMemory;

enum class ImageFormat { Raw };

struct ImageInfo {
    ImageFormat format;
    std::uint64_t load_address;
    std::uint64_t entry_point;
    std::size_t image_size;
};

ImageInfo load_raw_image(const std::string& path, GuestMemory& ram, std::uint64_t load_address);

} // namespace kvm
