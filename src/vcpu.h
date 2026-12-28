#pragma once

#include <cstddef>
#include <cstdint>

struct kvm_run;
class SerialConsole;

namespace kvm {

class System;
class Vm;

// One boot CPU (ID 0). Keep the VM and its RAM alive until this CPU is destroyed.
class Vcpu {
public:
    Vcpu(const System& system, const Vm& vm);
    ~Vcpu();

    Vcpu(const Vcpu&) = delete;
    Vcpu& operator=(const Vcpu&) = delete;

    void setup_real_mode(std::uint64_t entry_point);

    // One KVM_RUN. A signal returns nullptr. The next call overwrites the exit data.
    kvm_run* run_once();
    std::size_t mapping_size() const { return mapping_size_; }

private:
    std::size_t mapping_size_;
    int fd_;
    kvm_run* run_;
};

void run_until_halt(Vcpu& cpu, SerialConsole& serial);

} // namespace kvm
