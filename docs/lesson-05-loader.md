# Lesson 5 — Load a raw guest binary

[Previous lesson · Register guest RAM](lesson-04-vm-memory.md) · [All lessons](../README.md#lessons) · [Next lesson · Run one vCPU](lesson-06-vcpu.md)

**Where should the first instruction go?** Our assembly guest and loader agree on a fixed address. This makes it possible to check every byte of the program before creating a vCPU.

## 5.1 Follow the image from disk to RAM

After the [build](../README.md#build-and-run), run the loader tests from `~/mini-vmm` on the Linux host. Both tests leave the guest stopped.

```sh
ctest --test-dir build -V -R loader
```

1. **Build the guest.** [hello.asm](../src/hello.asm) is a 16-bit x86 program written in Intel syntax for GNU `as`. It sends a greeting to COM1 and halts when executed. [CMake](../CMakeLists.txt) assembles it to an object file, then uses GNU `ld` to resolve the message address and emit a flat binary. The linker and loader share `RAW_LOAD_ADDRESS` (`0x1000`).
2. **Load the bytes.** A raw image has no header. The [loader](../src/loader.cpp) checks the file size, obtains a bounds-checked view with `ram.bytes()`, and reads the file directly into that view. The [image metadata](../src/loader.h) records the load address as the entry point because the first byte is our first instruction.
3. **Verify the mapping.** [GuestMemory::write](../src/memory.cpp) copies a buffer into guest RAM. `read` copies bytes back out. The [loader test](../src/loader_test.cpp) places marker bytes immediately before and after the destination, loads the file, reads back the full image, and compares it with an independent file read. Both markers must remain unchanged.

## 5.2 Compare the two memory checks

The `loader` test uses an anonymous memory mapping. The `loader_kvm` test repeats the check in RAM registered with a live KVM VM and skips if `/dev/kvm` is inaccessible. The standalone `load` command is available on the `lesson/05-loader` branch.

**Lesson 5 checkpoint.** Look for the number of bytes verified at `0x1000` and confirmation that both boundary bytes were preserved. On newer branches, `-R loader` also matches the Linux header tests. Use `-R '^loader(_kvm)?$'` to select only the two raw-image tests.
