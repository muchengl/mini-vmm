#pragma once

#include <cstddef>

namespace kvm {

// Each System owns one /dev/kvm descriptor and closes it when it goes out of scope.
class System {
public:
    System();
    ~System();

    System(const System&) = delete;
    System& operator=(const System&) = delete;

    [[nodiscard]] int checked_api_version() const;
    [[nodiscard]] bool supports_user_memory() const;
    [[nodiscard]] std::size_t vcpu_mmap_size() const;

private:
    int query(unsigned long request, const char* name, unsigned long argument = 0) const;

    int fd_;
};

} // namespace kvm
