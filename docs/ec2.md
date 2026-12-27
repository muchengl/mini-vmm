# EC2 lab guide

Run these commands from the project root on your Mac. Start with step 1 in each new terminal. Later commands reuse its shell variables. If you have no lab yet, see the [Terraform quick start](terraform-quickstart.md).

## 1. Find the instance and check its state

```sh
export PATH="$HOME/.local/opt/aws-cli:$PATH"
profile=$(jq -er .aws_profile infra/terraform.tfvars.json)
region=$(jq -er .region infra/terraform.tfvars.json)
expected=$(jq -er .aws_account_id infra/terraform.tfvars.json)
instance_id=$(terraform -chdir=infra output -raw instance_id)
aws ec2 describe-instances --profile "$profile" --region "$region" \
  --instance-ids "$instance_id" --output json |
  jq -e --arg expected "$expected" '.Reservations[] | select(.OwnerId == $expected) |
    .Instances[] | {InstanceId, State: .State.Name, InstanceType, PublicIpAddress}'
```

The filter shows only instances owned by the configured account. If it returns nothing, check the account, region, and Terraform state. For expired credentials, run `aws login --profile "$profile" --region "$region"` or `aws sso login --profile "$profile"` for IAM Identity Center. Then retry the check.

If the instance is already running, go to step 3.

## 2. Start the instance

Run this command only if the instance is `stopped`. Starting it incurs compute charges.

```sh
aws ec2 start-instances --profile "$profile" --region "$region" --instance-ids "$instance_id"
```

## 3. Wait for readiness and connect

[The public IPv4 address can change after a stop and start](https://docs.aws.amazon.com/AWSEC2/latest/UserGuide/Stop_Start.html). Query EC2 before connecting. The `public_ip` output in Terraform reflects the last state update.

```sh
aws ec2 wait instance-running --profile "$profile" --region "$region" --instance-ids "$instance_id"
aws ec2 wait instance-status-ok --profile "$profile" --region "$region" --instance-ids "$instance_id"
ip=$(aws ec2 describe-instances --profile "$profile" --region "$region" \
  --instance-ids "$instance_id" --query 'Reservations[0].Instances[0].PublicIpAddress' --output text)
printf 'EC2 %s   IPv4 %s\n' "$instance_id" "$ip"
```

If the address is empty or `None`, repeat step 1. If you set a custom `ssh_public_key_path`, replace the path after `-i` with the matching private key path in each SSH command. SSH stores the host fingerprint under an alias based on instance ID and region. Verify the fingerprint on your first connection.

```sh
ssh -o IdentitiesOnly=yes -o "HostKeyAlias=$instance_id.$region.ec2" \
  -i ~/.ssh/id_ed25519 "ubuntu@$ip"
```

## 4. Verify KVM on the host

If you are already logged into Ubuntu, run `exit` first. Run both SSH commands from your Mac. The first waits for cloud-init to install dependencies and configure the KVM group. Expect `done`. If it fails, check `cloud-init status --long` on the host.

```sh
ssh -o IdentitiesOnly=yes -o "HostKeyAlias=$instance_id.$region.ec2" \
  -i ~/.ssh/id_ed25519 "ubuntu@$ip" 'cloud-init status --wait'
```

A fresh session picks up the group membership. Use the regular Ubuntu account for these checks.

```sh
ssh -o IdentitiesOnly=yes -o "HostKeyAlias=$instance_id.$region.ec2" \
  -i ~/.ssh/id_ed25519 "ubuntu@$ip" '
    set -e
    uname -m
    id -nG
    ls -l /dev/kvm
    test -r /dev/kvm
    test -w /dev/kvm
    echo "KVM device accessible"
    kvm-ok
    g++ --version
  '
```

Look for `x86_64`, membership in `kvm`, read and write access to the device, available KVM acceleration, and the compiler version. If the device is missing, run `lsmod | grep kvm` on the host and check the instance's nested virtualization settings. These checks cover the host. Executing guest code requires a separate test.

## 5. Stop the instance and keep the disk

**Closing SSH leaves the instance running.** Save your remote work and run `exit` to return to the local terminal where you set the variables in step 1.

```sh
aws ec2 stop-instances --profile "$profile" --region "$region" --instance-ids "$instance_id"
aws ec2 wait instance-stopped --profile "$profile" --region "$region" --instance-ids "$instance_id"
aws ec2 describe-instances --profile "$profile" --region "$region" --instance-ids "$instance_id" \
  --query 'Reservations[0].Instances[0].State.Name' --output text
```

The final command should print `stopped`. EBS storage charges continue while the volume exists. If the wait times out or is interrupted, query the instance state again. For SSH timeouts after a network change, see [update the SSH source](../infra/README.md#update-the-ssh-source). To remove all lab resources, see [destroy the lab](../infra/README.md#destroy-the-lab).
