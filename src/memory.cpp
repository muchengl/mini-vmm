#include "memory.h"

#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <stdexcept>
#include <system_error>

namespace kvm {

GuestMemory::GuestMemory(std::size_t size)
{
    const long page_size = ::sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        throw std::runtime_error("Cannot determine host page size");
    }
    if (size == 0 || size % page_size != 0) {
        throw std::invalid_argument("Guest RAM must be a positive multiple of the host page size");
    }

    void* base = ::mmap(nullptr, size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) {
        throw std::system_error(errno, std::generic_category(), "mmap guest RAM");
    }
    ram_ = {static_cast<std::uint8_t*>(base), size};
}

GuestMemory::~GuestMemory()
{
    ::munmap(ram_.data(), ram_.size());
}

std::size_t GuestMemory::size() const
{
    return ram_.size();
}

std::span<std::uint8_t> GuestMemory::bytes(std::uint64_t guest_address, std::size_t length)
{
    // Subtract after checking the start so a large address cannot wrap around.
    if (guest_address > size() || length > size() - guest_address) {
        throw std::out_of_range("Guest physical address range exceeds RAM");
    }
    return ram_.subspan(guest_address, length);
}

} // namespace kvm
