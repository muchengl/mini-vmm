# KVM lab infrastructure

Run the commands from the project root. Start with the [Terraform quick start](../docs/terraform-quickstart.md). For startup, SSH, KVM checks, and shutdown, see the [EC2 guide](../docs/ec2.md).

## Default configuration

- One Ubuntu 24.04 LTS x86-64 host named `mini-vmm-dev` in `us-east-2`. The default [m7i.large](https://aws.amazon.com/ec2/instance-types/m7i/) has two vCPUs and 8 GiB of RAM. Terraform enables [nested virtualization](https://docs.aws.amazon.com/AWSEC2/latest/UserGuide/amazon-ec2-nested-virtualization.html).
- [Cloud-init](cloud-init.yaml) installs compilers, debugging tools, and kernel build dependencies. It loads `kvm_intel` and adds `ubuntu` to the `kvm` group. The host runs the VMM. Linux 6.6 is the planned guest kernel.
- The encrypted 20 GiB gp3 root volume persists when the instance stops. Terminating the instance deletes this volume. Compute, [EBS storage](https://aws.amazon.com/ebs/pricing/), and [public IPv4 addresses](https://aws.amazon.com/vpc/pricing/) have separate charges.
- Terraform manages eight resources comprising the instance, VPC, public subnet, internet gateway, route table, subnet association, security group, and EC2 key pair. Only the public key is uploaded. Password login and direct root login are disabled. The instance requires IMDSv2.

## Existing deployments and disk expansion

Check [variables.tf](variables.tf) for the defaults. Add overrides to the existing JSON object in your local `infra/terraform.tfvars.json`. Keep the original account, profile, and region.

- If your lab already uses an `m8i.large` and a 50 GiB volume, set `"instance_type": "m8i.large"` and `"root_volume_size_gib": 50` to preserve that configuration. [EBS volumes cannot shrink in place](https://docs.aws.amazon.com/ebs/latest/userguide/ebs-modify-volume.html). Investigate any unexpected replacement or deletion before applying the plan.
- Before a full kernel build, check space on the host with `df -h /`. To increase it, raise `root_volume_size_gib` (for example, to `50`). Follow the quick start to preview and apply the change. Then verify the partition and filesystem sizes with `lsblk` and `df -h /`.

## Update the SSH source

By default, Terraform queries `https://checkip.amazonaws.com/` during planning. The security group allows inbound TCP port 22 only from the resulting IPv4 `/32`. The `0.0.0.0/0` route and outbound rule provide internet access. After changing networks or VPNs, review the plan.

```sh
terraform -chdir=infra plan
```

If the only change is the expected SSH source update, run `terraform -chdir=infra apply` and inspect the final plan before confirming. If HTTPS and SSH use different network routes, set `ssh_ipv4` in your local variables file to the single public IPv4 address used by SSH, without the `/32` suffix. Remove that field to restore automatic detection.

## Destroy the lab

**Destroying the lab deletes all files on the root volume.** Back up remote code and experiment results first. To pause compute charges and keep the disk, [stop the instance](../docs/ec2.md#5-stop-the-instance-and-keep-the-disk).

```sh
terraform -chdir=infra plan -destroy
```

Check that the plan contains only the intended lab resources. Run the following command only when you intend to delete them. Review the final plan before entering `yes`.

```sh
terraform -chdir=infra destroy
```

Keep the local Terraform state and backups until destruction completes. Destroy the original lab under its original account and region before switching either. After rebuilding, read the new instance ID and verify its SSH host key.
