#!/usr/bin/env python3
"""Fetch the Lesson 8 kernel and inspect its x86 boot header without KVM."""

import argparse
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[1]
IMAGE = Path("images/openwrt-24.10.2-x86-64/bzImage")
URL = ("https://downloads.openwrt.org/releases/24.10.2/targets/x86/64/"
       "openwrt-24.10.2-x86-64-generic-kernel.bin")
# Published alongside the kernel in the release's sha256sums file.
SHA256 = "179d7164f8f0d163c5b11fe34043f25016dfbdcad01fd2b9a2f42f57ef0e26b7"


def verified_bytes(path):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != SHA256:
        raise ValueError(f"SHA-256 mismatch for {path.name}. Expected {SHA256}")
    return data


def fetch():
    path = ROOT / IMAGE
    if path.exists():
        return verified_bytes(path)

    print(f"Downloading {URL}", flush=True)
    path.parent.mkdir(parents=True, exist_ok=True)
    # Keep failed or interrupted downloads out of the image cache.
    with tempfile.TemporaryDirectory(dir=path.parent) as folder:
        temp = Path(folder) / "bzImage"
        subprocess.run([
            "curl", "--fail", "--silent", "--show-error", "--location",
            "--proto", "=https", "--max-time", "120", "--output", temp, URL,
        ], check=True)
        data = verified_bytes(temp)
        temp.replace(path)
        return data


def inspect(data):
    # https://docs.kernel.org/6.6/arch/x86/boot.html
    def number(offset, width):
        return int.from_bytes(data[offset:offset + width], "little")

    if len(data) < 0x208:
        raise ValueError("Truncated setup header")
    if data[0x1fe:0x200] != b"\x55\xaa" or data[0x202:0x206] != b"HdrS":
        raise ValueError("Invalid boot signature or missing HdrS")
    protocol = number(0x206, 2)
    version = f"{protocol >> 8}.{protocol & 0xff:02d}"
    if protocol != 0x020f:
        raise ValueError(f"Unsupported Linux boot protocol {version} (expected 2.15)")
    header_end = 0x202 + data[0x201]
    if not 0x26c <= header_end <= len(data):
        raise ValueError("Truncated setup header")
    if not data[0x211] & 1:
        raise ValueError("Expected a bzImage with LOADED_HIGH set")
    if not number(0x236, 2) & 1:
        raise ValueError("Expected XLF_KERNEL_64 for an x86-64 kernel")

    # setup_sects excludes the boot sector. Zero historically means four.
    sectors = data[0x1f1] or 4
    start = (1 + sectors) * 512
    size = number(0x1f4, 4) * 16
    if not 0 < size <= len(data) - start:
        raise ValueError("Missing or truncated protected-mode kernel")

    # The version string pointer is relative to the second sector.
    pointer = number(0x20e, 2)
    release = "unknown"
    if pointer:
        offset = 0x200 + pointer
        end = data.find(b"\0", offset, start)
        if end <= offset:
            raise ValueError("Invalid kernel version string in setup area")
        release = data[offset:end].split(b" ", 1)[0].decode("ascii")
        if not release.isprintable():
            raise ValueError("Invalid kernel release")

    print(f"Linux {release} (x86-64 bzImage), {len(data):,} bytes")
    print("\nOffset  File bytes               Field                 Value")

    def show(offset, width, name, value):
        raw = data[offset:offset + width].hex(" ")
        print(f"0x{offset:03x}   {raw:23}  {name:20}  {value}")

    show(0x1f1, 1, "setup_sects", f"{sectors} sectors")
    show(0x1f4, 4, "syssize", f"{size // 16:,} units of 16 bytes")
    show(0x1fe, 2, "boot_flag", "0xaa55")
    show(0x202, 4, "header", "HdrS")
    show(0x206, 2, "version", version)
    show(0x20e, 2, "kernel_version", f"0x{pointer:x} relative to 0x200")
    show(0x211, 1, "loadflags", "LOADED_HIGH set")
    show(0x214, 4, "code32_start", f"0x{number(0x214, 4):08x}")
    show(0x230, 4, "kernel_alignment", f"{number(0x230, 4):,} bytes")
    show(0x234, 1, "relocatable_kernel", "yes" if data[0x234] else "no")
    show(0x236, 2, "xloadflags", "XLF_KERNEL_64 set")
    show(0x258, 8, "pref_address", f"0x{number(0x258, 8):08x}")
    show(0x260, 4, "init_size", f"{number(0x260, 4):,} bytes")
    offset = number(0x268, 4)
    show(0x268, 4, "kernel_info_offset", f"0x{offset:x} from startup_32" if offset else "absent")
    print(f"\nProtected-mode file offset = (1 + {sectors}) * 512 = {start:,} (0x{start:x})")
    print(f"Protected-mode size = {size:,} bytes")
    print(f"Startup bytes at 0x{start:x} = {data[start:start + 16].hex(' ')}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inspect", type=Path, metavar="FILE",
                        help="inspect a local bzImage without downloading or checking the release hash")
    args = parser.parse_args()
    if args.inspect:
        data = args.inspect.read_bytes()
        print(f"Local image {args.inspect} (unverified)")
    else:
        data = fetch()
        print(f"Verified {IMAGE}\nSHA-256 {SHA256}")
    inspect(data)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"linux-image: {error}")
