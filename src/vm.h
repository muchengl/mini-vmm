#pragma once

#include "memory.h"

#include <memory>

namespace kvm {

class System;

class Vm {
public:
    explicit Vm(const System& system);
    ~Vm();

    Vm(const Vm&) = delete;
    Vm& operator=(const Vm&) = delete;

    // The VM owns the mapping. The returned reference lives as long as the VM.
    GuestMemory& add_ram(std::size_t size);

private:
    friend class Vcpu;
    int fd_;
    std::unique_ptr<GuestMemory> ram_;
};

} // namespace kvm
