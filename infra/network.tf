# Use a dedicated VPC and security group. Never edit a shared/default SSH rule.
data "aws_ec2_instance_type_offerings" "lab" {
  location_type = "availability-zone"
  filter {
    name   = "instance-type"
    values = [var.instance_type]
  }
}

locals {
  zones = sort(distinct([
    for az in data.aws_ec2_instance_type_offerings.lab.locations : az
    if can(regex("^${var.region}[a-z]$", az))
  ]))
}

resource "aws_vpc" "lab" {
  cidr_block           = "10.68.0.0/24"
  enable_dns_support   = true
  enable_dns_hostnames = true
  tags                 = { Name = "mini-vmm" }
}

resource "aws_subnet" "lab" {
  vpc_id            = aws_vpc.lab.id
  cidr_block        = aws_vpc.lab.cidr_block
  availability_zone = try(local.zones[0], null)
  tags              = { Name = "mini-vmm-public" }

  lifecycle {
    # A newly available zone must not move an existing machine.
    ignore_changes = [availability_zone]
    precondition {
      condition     = length(local.zones) > 0
      error_message = "No standard AZ in ${var.region} offers ${var.instance_type}."
    }
  }
}

resource "aws_internet_gateway" "lab" {
  vpc_id = aws_vpc.lab.id
  tags   = { Name = "mini-vmm" }
}

resource "aws_route_table" "lab" {
  vpc_id = aws_vpc.lab.id
  tags   = { Name = "mini-vmm-public" }
  route {
    cidr_block = "0.0.0.0/0"
    gateway_id = aws_internet_gateway.lab.id
  }
}

resource "aws_route_table_association" "lab" {
  subnet_id      = aws_subnet.lab.id
  route_table_id = aws_route_table.lab.id
}
