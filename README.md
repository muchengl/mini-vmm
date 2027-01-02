# Mini VMM

Mini VMM is a hands-on project for building an x86-64 virtual machine monitor in C++20 with Linux KVM. The first operating system milestone is to boot Linux 6.6 directly and reach a BusyBox shell over a virtual serial port.

**Resume with [Lesson 9 — Configure the vCPU for Linux](docs/lesson-09-vcpu.md).** Lesson 8 prepares guest memory. Lesson 9 explains the CPU setup we plan to implement next.

## Lessons

Start with [the build instructions](#build-and-run) if this is your first time running Mini VMM. Each tutorial links to its source files and the next lesson.

| Lesson | What you'll learn |
| --- | --- |
| [1. Query the KVM API version](docs/lesson-01-kvm.md) | Open `/dev/kvm` and check that the host API matches the Linux headers. |
| [2. Put KVM queries behind a C++ interface](docs/lesson-02-abstraction.md) | Manage the system descriptor and query KVM capabilities. |
| [3. Host and guest I/O](docs/lesson-03-io.md) | Trace a guest serial write from a KVM exit to the host terminal. |
| [4. Create a VM and register guest RAM](docs/lesson-04-vm-memory.md) | Map 128 MiB of host memory into the guest's physical address space. |
| [5. Load a raw guest binary](docs/lesson-05-loader.md) | Copy `hello.bin` into guest RAM and verify its bytes. |
| [6. Execute the guest on one vCPU](docs/lesson-06-vcpu.md) | Run the guest, handle port I/O and detect a halt. |
| [7. Talk to a guest through COM1](docs/lesson-07-serial.md) | Send keyboard input to the echo guest and read its replies. |
| [8. Prepare guest memory for Linux](docs/lesson-08-linux-loader.md) | Load a Linux kernel and prepare the memory map and boot parameters. |
| [9. Configure the vCPU for Linux](docs/lesson-09-vcpu.md) | Follow the kernel entry point and boot page address into the CPU registers. |

## Development environment

Edit the source locally. Build, debug, and run it on an x86-64 Linux host with read and write access to `/dev/kvm`. The optional [EC2 lab](infra/README.md) provides an Ubuntu 24.04 host with a C++20 compiler, CMake, Ninja, and nested virtualization. The examples below assume a Mac development machine and a remote Linux host.

## Build and run

Run the following command from the project root on your Mac while the instance is running. For the first connection, follow the [EC2 guide](docs/ec2.md#3-wait-for-readiness-and-connect) to verify the SSH host key.

```sh
./scripts/remote-build.sh --run
```

The script reads the instance ID from Terraform state, checks the AWS account and current public IP with EC2, then uploads the files and builds in Debug mode over SSH. A successful run ends with `KVM API version: 12`. Omit `--run` to upload and build only. The script never starts or stops the instance.

Edit the source on your Mac. Each upload replaces only the files in the [upload list](scripts/remote-build.sh) under `~/mini-vmm/` on Ubuntu. The remote `build/` and `images/` directories stay in place. When adding source files, update both [CMakeLists.txt](CMakeLists.txt) and the upload list.

To rebuild and run directly on Ubuntu, use the remote copy.

```sh
cd ~/mini-vmm
./scripts/build.sh
ctest --test-dir build --output-on-failure
./build/mini-vmm version
./build/mini-vmm info
./build/mini-vmm create
./build/mini-vmm run build/hello.bin
./build/mini-vmm run build/echo.bin
```

Running without arguments is equivalent to `version`. To see the system calls behind `info` on Ubuntu, run `strace -P /dev/kvm -e trace=openat,ioctl,close ./build/mini-vmm info`.

## Guest boot plan

The [roadmap](docs/roadmap.md) covers direct Linux boot, an interactive BusyBox shell, Bash scripts, persistent storage and compiling SQLite inside the guest. Each lesson has a check you can run before moving on.

Direct boot lets the VMM choose the kernel and initial filesystem. Linux can later mount a disk as its root filesystem. The [Ubuntu 24.04 Minimal amd64 cloud image](https://cloud-images.ubuntu.com/minimal/releases/noble/release/) is an optional QCOW2 disk, separate from the bootable kernel. The lab convention is to keep it under `~/mini-vmm/images/ubuntu-24.04-minimal-amd64/` with its source URL and signed checksums.

## Lab operations

Run the local commands from the project root. Terraform manages the lab, the AWS CLI queries the instance and changes its power state, and OpenSSH connects to the host.

| Task | Guide |
| --- | --- |
| Check the account, look for an existing lab, and preview the first deployment | [Terraform quick start](docs/terraform-quickstart.md) |
| Start the instance, connect, and verify KVM | [EC2 guide](docs/ec2.md) |
| Stop compute and keep the disk | [Stop the instance](docs/ec2.md#5-stop-the-instance-and-keep-the-disk) |
| Resize the disk, update SSH access, or remove the lab | [Infrastructure guide](infra/README.md) |

## Local infrastructure checks

Run `terraform -chdir=infra init` once per checkout to install the providers. The tests use simulated AWS and HTTP providers and a test public key. You can run them without an AWS login or a personal SSH key.

```sh
terraform -chdir=infra fmt -check -recursive
terraform -chdir=infra validate
terraform -chdir=infra test
```

Keep the provider lock file and the example variables file under version control. Keep local variables, state, plans, private keys, and guest images out of Git.
