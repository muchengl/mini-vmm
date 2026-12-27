#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace kvm {

// One contiguous region starting at guest physical address zero.
class GuestMemory {
public:
    explicit GuestMemory(std::size_t size);
    ~GuestMemory();

    GuestMemory(const GuestMemory&) = delete;
    GuestMemory& operator=(const GuestMemory&) = delete;

    std::size_t size() const;
    std::span<std::uint8_t> bytes(std::uint64_t guest_address, std::size_t length);

private:
    std::span<std::uint8_t> ram_;
};

} // namespace kvm
