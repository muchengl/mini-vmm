#!/usr/bin/env bash
set -euo pipefail

if [[ $# -gt 1 || ($# -eq 1 && ${1:-} != --run) ]]; then
    echo "Usage: $0 [--run]" >&2
    exit 2
fi

cd "$(dirname "$0")/.."
export PATH="$HOME/.local/opt/aws-cli:$PATH"
config=infra/terraform.tfvars.json
profile=$(jq -er .aws_profile "$config")
region=$(jq -er .region "$config")
expected=$(jq -er .aws_account_id "$config")
public_key=$(jq -er '.ssh_public_key_path // "~/.ssh/id_ed25519.pub"' "$config")
key=${public_key%.pub}
if [[ $key == "~/"* ]]; then
    key="$HOME/${key:2}"
fi

# Terraform identifies the instance. Ask EC2 for its current IP after a restart.
instance_id=$(terraform -chdir=infra output -raw instance_id)
instance=$(aws ec2 describe-instances --profile "$profile" --region "$region" \
    --instance-ids "$instance_id" --output json --no-cli-pager)
ip=$(jq -er --arg owner "$expected" --arg id "$instance_id" '
    .Reservations[] | select(.OwnerId == $owner) | .Instances[] |
    select(.InstanceId == $id and .State.Name == "running") |
    .PublicIpAddress | strings | select(length > 0)
' <<< "$instance") || {
    echo "No matching running instance with a public IP. Check the AWS account and instance status." >&2
    exit 1
}

remote='mkdir -p "$HOME/mini-vmm" && cd "$HOME/mini-vmm" && tar -xf - && ./scripts/build.sh'
if [[ ${1:-} == --run ]]; then
    remote+=' && exec ./build/mini-vmm'
fi

# Send the build inputs and kernel inspection script. Leave images on the host.
COPYFILE_DISABLE=1 tar --format=ustar -cf - \
    CMakeLists.txt scripts/linux-image.py include/kvm.hpp src/io.h src/io.cpp src/io_test.cpp \
    src/hello.asm src/echo.asm src/serial.h src/serial.cpp scripts/echo-test.sh \
    src/loader.h src/loader.cpp src/loader_test.cpp \
    src/linux_loader.cpp src/linux_boot.cpp src/linux_loader_test.cpp \
    src/kvm.cpp src/main.cpp src/memory.h src/memory.cpp src/memory_test.cpp \
    src/vm.h src/vm.cpp src/vcpu.h src/vcpu.cpp src/vcpu_test.cpp scripts/build.sh |
    ssh -o IdentitiesOnly=yes -o "HostKeyAlias=$instance_id.$region.ec2" \
        -o StrictHostKeyChecking=yes -o ConnectTimeout=10 \
        -i "$key" "ubuntu@$ip" "$remote"
