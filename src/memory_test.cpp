#include "memory.h"

#include <unistd.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

static void check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static bool rejects_range(kvm::GuestMemory& ram, std::uint64_t address, std::size_t length)
{
    try {
        ram.bytes(address, length);
    } catch (const std::out_of_range&) {
        return true;
    }
    return false;
}

int main()
{
    const std::size_t page = ::sysconf(_SC_PAGESIZE);
    for (std::size_t size : {std::size_t{0}, page - 1}) {
        try {
            kvm::GuestMemory invalid(size);
            check(false, "accepted an invalid RAM size");
        } catch (const std::invalid_argument&) {
            // Both zero bytes and a partial page must be rejected.
        }
    }

    kvm::GuestMemory ram(2 * page);
    check(ram.size() == 2 * page, "mapping size");
    auto all = ram.bytes(0, ram.size());
    check(all[0] == 0 && all.back() == 0, "anonymous RAM starts at zero");

    auto pair = ram.bytes(page - 1, 2);
    pair[0] = 0x12;
    pair[1] = 0x34;
    check(all[page - 1] == 0x12 && all[page] == 0x34, "shared bytes across page boundary");
    check(ram.bytes(ram.size(), 0).empty(), "empty range at end of RAM");
    check(rejects_range(ram, ram.size() - 1, 2), "range crosses end of RAM");
    check(rejects_range(ram, UINT64_MAX, 2), "address overflow");
    check(rejects_range(ram, 1, SIZE_MAX), "length overflow");

    const std::array<std::uint8_t, 4> source{0, 0xff, 0x80, 1};
    std::array<std::uint8_t, 4> result{};
    const auto start = ram.size() - source.size();
    ram.write(start, source);
    ram.read(start, result);
    check(result == source && all.back() == 1, "copy up to the last byte");
    ram.write(ram.size(), {});
    ram.read(ram.size(), {});

    try {
        ram.write(start + 1, source);
        check(false, "accepted an out-of-bounds write");
    } catch (const std::out_of_range&) {
        ram.read(start, result);
        check(result == source, "failed write changed RAM");
    }
    try {
        ram.read(UINT64_MAX, result);
        check(false, "accepted an out-of-bounds read");
    } catch (const std::out_of_range&) {
        check(result == source, "failed read changed the destination");
    }
}
