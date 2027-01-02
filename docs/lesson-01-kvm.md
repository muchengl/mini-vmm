# Lesson 1 — Query the KVM API version

[All lessons](../README.md#lessons) · [Next lesson · Wrap KVM queries in C++](lesson-02-abstraction.md)

**Can this process talk to KVM?** The first step is to open the Linux KVM device and check that the running kernel and our build agree on the API version.

## 1.1 Query the host

Follow the [build instructions](../README.md#build-and-run), then run the following from `~/mini-vmm` on the x86-64 Linux host. The process needs read and write access to `/dev/kvm`.

```sh
./build/mini-vmm version
```

On the lab host, expect this line.

```text
KVM API version: 12
```

## 1.2 Follow the system calls

The first program opened `/dev/kvm`, queried the running kernel with `KVM_GET_API_VERSION`, and compared the result with `KVM_API_VERSION` from the Linux headers. To review the original implementation, run `git show 0f1eda5c6:src/main.cpp` in your local Git checkout.

In the current checkout, [`main.cpp`](../src/main.cpp) calls [`System::checked_api_version()`](../src/kvm.cpp). On the Linux host, watch what that C++ method asks the kernel to do.

```sh
strace -P /dev/kvm -e trace=openat,ioctl,close ./build/mini-vmm info
```

**Lesson 1 checkpoint.** Find the descriptor returned when the process opens `/dev/kvm`. Follow it through `KVM_GET_API_VERSION` and `close`. The `info` command also issues two queries that we will examine in Lesson 2.
