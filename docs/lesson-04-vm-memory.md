# Lesson 4 — Create a VM and register guest RAM

[Previous lesson · Host and guest I/O](lesson-03-io.md) · [All lessons](../README.md#lessons) · [Next lesson · Load a raw binary](lesson-05-loader.md)

**How can the VMM and a guest see the same bytes?** The VMM allocates memory in its own process and tells KVM which guest addresses should refer to it.

## 4.1 Create the machine and its memory

After the [build](../README.md#build-and-run), run the following from `~/mini-vmm` on the Linux host.

```sh
./build/mini-vmm create
```

Follow the VM constructor and `register_ram` in [src/main.cpp](../src/main.cpp). The command creates a temporary VM, registers one 128 MiB region, prints its guest address range, and releases it. There is no vCPU or guest code yet.

1. **Create the machine.** [vm.h](../src/vm.h) declares `Vm`. Its [constructor](../src/vm.cpp) sends `KVM_CREATE_VM` to the system descriptor. KVM returns a separate descriptor for the empty VM.
2. **Map the bytes.** `Vm::add_ram` creates a [GuestMemory](../src/memory.h). Its [constructor](../src/memory.cpp) calls `mmap` to obtain a zero-filled, writable region in the host process. The size must be a positive multiple of the host page size.
3. **Connect the two.** `Vm::add_ram` sends `KVM_SET_USER_MEMORY_REGION` to the VM descriptor. Slot 0 maps guest physical addresses `0x00000000` through `0x07ffffff` to the host mapping. Registration gives KVM the address and length of the existing bytes.
4. **Release the resources.** The VM owns the registered memory. On normal exit, the VM destructor closes the VM descriptor before `GuestMemory` calls `munmap`. If registration fails, the temporary memory owner releases the mapping automatically.

## 4.2 Inspect the mapping

For example, `ram.bytes(0x1000, 4)` gives the loader a four-byte view starting 4,096 bytes into the mapping. Writes through that view change the bytes a future vCPU will see at physical addresses `0x1000` through `0x1003`. The [memory test](../src/memory_test.cpp) checks that views share the same bytes and out-of-range requests fail.

Run the memory test without KVM, then observe the live VM creation on Ubuntu.

```sh
ctest --test-dir build -V -R '^memory$'
strace -e trace=ioctl,mmap,munmap,close ./build/mini-vmm create
```

**Lesson 4 checkpoint.** Find `KVM_CREATE_VM` and follow the descriptor it returns. The earlier mappings belong to program startup.
