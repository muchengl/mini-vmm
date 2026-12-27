variable "aws_profile" {
  type        = string
  description = "AWS CLI profile for console login or IAM Identity Center."
  nullable    = false
  validation {
    condition     = length(trimspace(var.aws_profile)) > 0
    error_message = "Choose a named AWS CLI profile."
  }
}

variable "aws_account_id" {
  type        = string
  description = "Only use this AWS account, even if the active login changes."
  nullable    = false
  validation {
    condition     = can(regex("^[0-9]{12}$", var.aws_account_id))
    error_message = "Expected a 12-digit AWS account ID."
  }
}

variable "region" {
  type        = string
  default     = "us-east-2"
  description = "AWS region for this lab. Destroy the old lab before switching regions."
}

variable "instance_type" {
  type        = string
  default     = "m7i.large"
  nullable    = false
  description = "Intel x86-64 EC2 type with nested virtualization."
  validation {
    condition     = contains(["m8i.large", "m8i.xlarge", "m7i.large", "m7i.xlarge"], var.instance_type)
    error_message = "Choose a supported M8i or M7i lab instance."
  }
}

variable "root_volume_size_gib" {
  type        = number
  default     = 20
  description = "Encrypted gp3 root volume in GiB. Keep at least the current size for an existing lab."
  nullable    = false
  validation {
    condition     = var.root_volume_size_gib > 0 && floor(var.root_volume_size_gib) == var.root_volume_size_gib
    error_message = "Use a positive whole number of GiB for the root volume."
  }
}

variable "ssh_public_key_path" {
  type        = string
  default     = "~/.ssh/id_ed25519.pub"
  description = "Path to an existing OpenSSH public key. The private key stays on the Mac."
  validation {
    condition     = endswith(var.ssh_public_key_path, ".pub")
    error_message = "Only an SSH public key (.pub) is accepted."
  }
}

variable "ssh_ipv4" {
  type        = string
  default     = null
  description = "Optional single public IPv4 without CIDR, for a VPN or proxy. Normally auto-detected."
}
