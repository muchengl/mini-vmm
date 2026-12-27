# Mini VMM

Mini VMM is a hands-on project for building an x86-64 virtual machine monitor in C++20 with Linux KVM. The first operating system milestone is to boot Linux 6.6 directly and reach a BusyBox shell over a virtual serial port.

## Development environment

Edit the source locally. Build, debug, and run it on an x86-64 Linux host with read and write access to `/dev/kvm`. The optional [EC2 lab](infra/README.md) provides an Ubuntu 24.04 host with a C++20 compiler, CMake, Ninja, and nested virtualization. The examples below assume a Mac development machine and a remote Linux host.

## Lesson 1 — Query the KVM API version

[src/main.cpp](src/main.cpp) opens `/dev/kvm`, queries the running kernel with `KVM_GET_API_VERSION`, and compares the result with `KVM_API_VERSION` from the Linux headers. Creating a VM, mapping memory, and configuring a vCPU come in later lessons.

Run the following command from the project root on your Mac while the instance is running. For the first connection, follow the [EC2 guide](docs/ec2.md#3-wait-for-readiness-and-connect) to verify the SSH host key.

```sh
./scripts/remote-build.sh --run
```

The script reads the instance ID from Terraform state, checks the AWS account and current public IP with EC2, then uploads the files and builds in Debug mode over SSH. A successful run ends with `KVM API version: 12`. Omit `--run` to upload and build only. The script never starts or stops the instance.

Edit the source on your Mac. Each upload replaces only `CMakeLists.txt`, `src/main.cpp`, and `scripts/build.sh` under `~/mini-vmm/` on Ubuntu. The remote `build/` directory stays in place for incremental builds. When adding source files, update both [CMakeLists.txt](CMakeLists.txt) and the [upload list](scripts/remote-build.sh).

To rebuild and run directly on Ubuntu, use the remote copy.

```sh
cd ~/mini-vmm
./scripts/build.sh
./build/mini-vmm
```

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
