#include "loader.h"
#include "memory.h"

#include <fstream>
#include <stdexcept>

namespace kvm {

ImageInfo load_raw_image(const std::string& path, GuestMemory& ram, std::uint64_t load_address)
{
    // Open at the end to check the entire destination range before writing.
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("Cannot open raw image: " + path);
    }
    const std::streamoff size = file.tellg();
    if (size < 0) {
        throw std::runtime_error("Cannot determine raw image size: " + path);
    }
    if (size == 0) {
        throw std::runtime_error("Empty raw image: " + path);
    }

    auto destination = ram.bytes(load_address, size);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(destination.data()), size)) {
        throw std::runtime_error("Could not read the full raw image: " + path);
    }

    // A flat binary has no header. Our guest starts at its first byte.
    return {ImageFormat::Raw, load_address, load_address, destination.size()};
}

} // namespace kvm
