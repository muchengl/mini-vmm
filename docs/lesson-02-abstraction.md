# Lesson 2 — Put KVM queries behind a C++ interface

[Previous lesson · Query the KVM API](lesson-01-kvm.md) · [All lessons](../README.md#lessons) · [Next lesson · Host and guest I/O](lesson-03-io.md)

**Who closes the KVM descriptor when a query fails?** Follow a single `kvm::System` object from construction to destruction.

## 2.1 Identify the owner

Start with [src/main.cpp](../src/main.cpp), then read [include/kvm.hpp](../include/kvm.hpp) and [src/kvm.cpp](../src/kvm.cpp). The executable links against `libkvm.a`. Its `kvm::System` object owns one host file descriptor. The constructor opens it, and the destructor closes it even when a query throws an exception. Copying is disabled so two objects cannot accidentally close the same descriptor.

## 2.2 Read the host capabilities

After the [build](../README.md#build-and-run), run this from `~/mini-vmm` on the Linux host.

```sh
./build/mini-vmm info
```

Match each line in the output to the method that produced it.

| Library method | Linux request | What it tells us |
| --- | --- | --- |
| `checked_api_version()` | `KVM_GET_API_VERSION` | Whether the running kernel matches the API version in our headers |
| `supports_user_memory()` | `KVM_CHECK_EXTENSION` with `KVM_CAP_USER_MEMORY` | Whether our process can supply guest RAM |
| `vcpu_mmap_size()` | `KVM_GET_VCPU_MMAP_SIZE` | How many bytes to map for communication with KVM per vCPU |

All three queries use the system descriptor. They do not create a VM. See the [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html) for the descriptor type each request accepts.

**Lesson 2 checkpoint.** Confirm that the host supports userspace guest memory. Keep the reported mapping size for Lesson 6. It describes the per-vCPU communication area, while the VMM chooses the size of guest RAM separately.
