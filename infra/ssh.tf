data "http" "current_ip" {
  count              = var.ssh_ipv4 == null ? 1 : 0
  url                = "https://checkip.amazonaws.com/"
  request_timeout_ms = 8000
  retry {
    attempts = 2
  }
  lifecycle {
    postcondition {
      condition     = self.status_code == 200
      error_message = "Public IP lookup failed. No SSH rule will be applied."
    }
  }
}

locals {
  ssh_ip = trimspace(var.ssh_ipv4 == null ? data.http.current_ip[0].response_body : var.ssh_ipv4)
  # Require one canonical IPv4 literal. Reject CIDRs, HTML, lists and private/local sources.
  valid_ip = (
    can(cidrnetmask("${local.ssh_ip}/32")) &&
    try(cidrhost("${local.ssh_ip}/32", 0) == local.ssh_ip, false) &&
    !can(regex("^(0|10|127|169[.]254|172[.](1[6-9]|2[0-9]|3[01])|192[.]168|100[.](6[4-9]|[7-9][0-9]|1[01][0-9]|12[0-7])|22[4-9]|2[34][0-9]|25[0-5])[.]", local.ssh_ip))
  )
  ssh_sources = local.valid_ip ? ["${local.ssh_ip}/32"] : []
  # Drop the local key's comment (it may contain an email or machine name).
  public_key = regex("^(?:ssh-ed25519|ssh-rsa) [A-Za-z0-9+/=]+", trimspace(file(pathexpand(var.ssh_public_key_path))))
}

resource "aws_key_pair" "lab" {
  key_name_prefix = "mini-vmm-"
  public_key      = local.public_key
}

resource "aws_security_group" "lab" {
  name_prefix = "mini-vmm-"
  description = "SSH from one developer IPv4 only"
  vpc_id      = aws_vpc.lab.id
  tags        = { Name = "mini-vmm-ssh" }

  # Keep the complete ingress set here so drift (including extra rules) is visible.
  ingress {
    description = "SSH from the developer Mac"
    protocol    = "tcp"
    from_port   = 22
    to_port     = 22
    cidr_blocks = local.ssh_sources
  }

  # Outbound access for package downloads and Git. No public inbound wildcard.
  egress {
    protocol    = "-1"
    from_port   = 0
    to_port     = 0
    cidr_blocks = ["0.0.0.0/0"]
  }

  lifecycle {
    precondition {
      condition     = local.valid_ip
      error_message = "Expected one public IPv4 without a subnet prefix. Refusing to open SSH."
    }
  }
}
