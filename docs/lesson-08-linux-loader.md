# Lesson 8 — Prepare guest memory for Linux

[Previous lesson · Talk over COM1](lesson-07-serial.md) · [All lessons](../README.md#lessons) · [Next lesson · Configure the vCPU for Linux](lesson-09-vcpu.md)

**What must be in guest RAM before Linux can execute?** In this lesson we load the kernel and describe the machine it will run on.

The loader prepares two addresses for the next lesson. The vCPU will start fetching instructions at `0x01000000` and will pass `0x7000` in `ESI` so Linux can find the machine description. These are guest physical addresses in our 128 MiB VM.

## 8.1 Fetch the kernel

Run this from the project root on macOS or Linux with Python 3.8+ and curl. This step needs no VM or KVM access.

```sh
./scripts/linux-image.py
```

The [script](../scripts/linux-image.py) downloads the standalone [OpenWrt 24.10.2 x86-64 generic kernel](https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/openwrt-24.10.2-x86-64-generic-kernel.bin) (Linux 6.6.93, [build configuration](https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/config.buildinfo)). It checks the pinned [SHA-256](https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/sha256sums) before saving the file as `images/openwrt-24.10.2-x86-64/bzImage`. Each subsequent run verifies the cached file offline and prints the same header. If the checksum fails, move the suspect file aside and rerun the script.

## 8.2 Read the setup header

Compare the script's table with the bytes on disk. The first command below sets the filename. The two dumps show the setup header and the start of the protected-mode code.

```sh
image=images/openwrt-24.10.2-x86-64/bzImage
hexdump -C -s 0x1f0 -n 128 "$image"
hexdump -C -s 0x4000 -n 16 "$image"
```

1. At offset `0x1fe`, read `55 aa` as the little-endian number `0xaa55`. At `0x202`, read `48 64 72 53` as the four ASCII characters `HdrS`.
2. At `0x1f1`, `1f` means 31 setup sectors. Add one boot sector to get `(1 + 31) * 512 = 0x4000`. The second dump starts there with `fc fa`. The remaining 5,735,424 bytes include startup code and the compressed kernel.
3. Compare the file offset with the guest addresses. The header's default `code32_start` is 1 MiB. This relocatable kernel prefers 16 MiB (`pref_address`) and requests 16 MiB alignment. For the [32-bit boot protocol](https://docs.kernel.org/6.6/arch/x86/boot.html#bit-boot-protocol), execution will start at the guest address we choose for those bytes. The loader must also check space for `init_size` (27,414,528 bytes).

To inspect another x86-64 image without a download or checksum comparison, run `./scripts/linux-image.py --inspect path/to/bzImage`. The script reports the detected protocol and stops if it differs from 2.15.

## 8.3 Select the loader

Follow [linux_boot_protocol](../src/linux_loader.cpp) in the [loader API](../src/loader.h). It needs only the first 520 bytes to verify the signatures and read the two bytes at `0x206`. For example, `0f 02` is little-endian `0x020f`, protocol 2.15. The release string `6.6.93` is for display and may be absent.

`inspect_linux_image` calls the only supported parser, `parse_2_15`, for [x86 boot protocol 2.15](https://docs.kernel.org/6.6/arch/x86/boot.html). Other versions produce an error before any write to RAM. The parser checks the 64-bit flag, setup and kernel sizes, placement and initialization space. If the image includes a `kernel_info` block, the parser also checks its `LToP` signature and lengths.

## 8.4 Load the protected-mode code

After the [remote build](../README.md#build-and-run), run these commands from `~/mini-vmm` on the Linux lab host.

```sh
./scripts/linux-image.py
./build/mini-vmm load-linux images/openwrt-24.10.2-x86-64/bzImage
ctest --test-dir build -V -R linux
```

Follow [`prepare_linux_kernel`](../src/linux_boot.cpp) to see the two steps that prepare guest RAM.

1. `load_linux_image` validates the entire layout before the first write, then copies `syssize * 16` bytes starting just after setup. For the pinned kernel, file offset `0x4000` becomes guest address `0x01000000`, the future 32-bit entry point.
2. `prepare_boot_params` uses the validated setup header and the chosen entry point to write the boot page and serial command line. The command exits without creating a vCPU.

## 8.5 Tell Linux where to find its boot parameters

How will Linux find the command line? The [32-bit boot protocol](https://docs.kernel.org/6.6/arch/x86/boot.html#bit-boot-protocol) tells Linux to look in `ESI` for the address of a 4 KiB structure called `boot_params`. The VMM chooses where to put this structure. Linux calls it the [zero page](https://docs.kernel.org/6.6/arch/x86/zero-page.html) even when it lives at a nonzero address.

For our pinned image, follow the two addresses that Lesson 9 will put into registers. At entry, the segments will be flat and paging disabled, so these addresses refer directly to guest RAM.

```text
EIP = 0x01000000  -->  startup_32 (the first kernel instructions)

ESI = 0x00007000  -->  boot_params
                       +0x1e8  e820_entries = 3
                       +0x214  code32_start = 0x01000000
                       +0x228  cmd_line_ptr = 0x00020000  -->  "console=ttyS0\0"
                       +0x2d0  e820_table[0..2]
```

For example, `0x7000 + 0x228 = 0x7228`. The four bytes at `0x7228` hold a pointer. Linux follows it to read the text at `0x20000`. The E820 memory map lives inside the page itself, starting at `0x72d0`.

[`prepare_boot_params`](../src/linux_boot.cpp) starts with a zeroed page, copies just the setup header from the image and updates `code32_start` to match the relocated kernel. It adds the command-line pointer and three E820 entries. The first 640 KiB is usable RAM, the legacy PC device area up to 1 MiB is reserved, and the rest of RAM is usable.

| Guest physical addresses (inclusive) | Contents in our 128 MiB VM |
| --- | --- |
| `0x00007000–0x00007fff` | Boot parameters, including the setup header and E820 map |
| `0x00020000–0x0002000d` | Serial console command line with its terminating zero |
| `0x01000000–0x015783ff` | Kernel bytes copied from the image |
| `0x01000000–0x02a24fff` | Space Linux needs during initialization, including the copied bytes |
| `0x07000000–0x07ffffff` | 16 MiB left free for a future initramfs |

The initramfs space is a loader placement choice. It remains usable RAM in E820. Both ramdisk fields stay zero until we supply an archive.

## 8.6 Verify the prepared memory

[`linux_loader`](../src/linux_loader_test.cpp) uses synthetic headers to check bounds, overlap and failed loads. `linux_image` compares all 5,735,424 loaded bytes and both neighboring bytes, then checks the boot page, memory map and command line in anonymous memory. `linux_image_kvm` repeats the checks in KVM-registered RAM. The two image tests skip if the file is missing, and the live test also skips without KVM access.

**Lesson 8 checkpoint.** Record the entry point and `boot_params` address from the `load-linux` output. [Lesson 9](lesson-09-vcpu.md) uses those values to configure the vCPU.
