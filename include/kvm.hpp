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

    int checked_api_version() const;
    bool supports_user_memory() const;
    std::size_t vcpu_mmap_size() const;

private:
    friend class Vm;
    int fd_;
};

} // namespace kvm
