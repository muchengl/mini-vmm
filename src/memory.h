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
    void read(std::uint64_t guest_address, std::span<std::uint8_t> destination) const;
    void write(std::uint64_t guest_address, std::span<const std::uint8_t> source);

private:
    void check_range(std::uint64_t guest_address, std::size_t length) const;
    std::span<std::uint8_t> ram_;
};

} // namespace kvm
