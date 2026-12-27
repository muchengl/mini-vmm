# Mini VMM project guide

Use English for all documentation, filenames, code comments, program messages, commit messages, and project discussions. Read the root README.md first to understand the current lesson.

## Development

- Keep C++20 changes small enough to review as one lesson. Discuss the design before implementing a new milestone. When asked to implement it, edit the project files directly.
- Edit locally and build and run KVM on an x86-64 Linux host. The README lists the local Terraform checks. Report mock test results separately from live KVM results.
- Keep personal details out of source files, examples, logs, and Git metadata. Check the staged changes and Git identity before publishing. Use a GitHub username and a GitHub-provided noreply email address for this repository.

## EC2 lab

Run Terraform, AWS CLI, and OpenSSH commands from the project root. Use the [Terraform quick start](docs/terraform-quickstart.md) for deployment, the [EC2 guide](docs/ec2.md) for routine operations, and the [infrastructure guide](infra/README.md) for disk changes and teardown.

Read the profile, account, and region from the local `infra/terraform.tfvars.json`. Identify the instance through the project's Terraform state and query EC2 for the current public IP before connecting. If state is missing and a matching instance exists, confirm ownership before creating anything.

Keep previews, creation, startup, shutdown, and destruction separate. Only perform the requested operation. Never publish local variables, state, plan files, credentials, SSH keys from the lab, or full account numbers.
