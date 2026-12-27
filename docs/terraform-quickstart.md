# Set up an EC2 host for KVM

Run these commands from the project root. Keep using the same `infra/` directory for the lifetime of the lab. Steps 1 and 2 verify the configuration and preview changes. **Step 3 creates billable resources.**

## 1. Check the AWS account

Install Terraform, AWS CLI v2, jq, and OpenSSH. If `infra/terraform.tfvars.json` does not exist, copy the [example](../infra/terraform.tfvars.json.example) to that path. Set your AWS CLI profile, 12-digit account ID, and region in the local copy. The default public key path is `~/.ssh/id_ed25519.pub`.

The PATH line below supports an AWS CLI installed under the home directory. Skip it if the correct CLI is already on your PATH.

```sh
export PATH="$HOME/.local/opt/aws-cli:$PATH"
terraform -chdir=infra init
terraform -chdir=infra validate
profile=$(jq -er .aws_profile infra/terraform.tfvars.json)
region=$(jq -er .region infra/terraform.tfvars.json)
expected=$(jq -er .aws_account_id infra/terraform.tfvars.json)
printf 'Profile %s   Region %s\n' "$profile" "$region"
aws sts get-caller-identity --profile "$profile" --region "$region" --output json |
  jq -e --arg expected "$expected" '.Account == $expected'
```

The last command should print `true`. If it prints `false`, check the profile and account before continuing. If your AWS CLI console session has expired, use [AWS console login](https://docs.aws.amazon.com/cli/latest/userguide/cli-configure-sign-in.html) and complete authentication in the browser.

```sh
export PATH="$HOME/.local/opt/aws-cli:$PATH"
aws login --profile "$profile" --region "$region"
```

For an IAM Identity Center profile, use `aws sso login --profile "$profile"` instead. Repeat the account check after signing in.

## 2. Check for an existing lab and preview changes

```sh
aws ec2 describe-instances --profile "$profile" --region "$region" \
  --filters 'Name=tag:Name,Values=mini-vmm-dev' \
            'Name=instance-state-name,Values=pending,running,stopping,stopped' \
  --query 'Reservations[].Instances[].[InstanceId,State.Name,InstanceType]' --output table
terraform -chdir=infra state list
```

On a first deployment the cloud query should find no matching instance. Terraform may report `No state file was found`. If a matching instance exists, compare its ID with `terraform -chdir=infra output -raw instance_id`. If the state is missing or the IDs differ, locate the original state and confirm ownership before proceeding. Terraform does not automatically adopt instances with matching names.

```sh
terraform -chdir=infra plan
```

For a new lab, expect eight resources, including one EC2 instance. Check for an `m7i.large` with nested virtualization enabled, an encrypted 20 GiB gp3 root volume, and inbound TCP port 22 limited to your public IPv4 `/32`. For an existing lab, see [existing deployments and disk expansion](../infra/README.md#existing-deployments-and-disk-expansion).

## 3. Create the host and connect

Run the following command only when ready to create the resources. Terraform generates a fresh plan. Review it before entering `yes`.

```sh
terraform -chdir=infra apply
```

Keep `infra/terraform.tfstate` and its backups private. The instance starts automatically. Follow the [EC2 guide](ec2.md) to connect, verify KVM, and stop the instance when finished.
