# All AWS actions, including cleanup, are simulated in memory.
mock_provider "aws" {
  mock_data "aws_ec2_instance_type_offerings" {
    defaults = { locations = ["us-east-2b", "us-east-2a"] }
  }
  mock_data "aws_ssm_parameter" {
    defaults = { value = "ami-0123456789abcdef0" }
  }
  mock_resource "aws_instance" {
    defaults = { public_ip = "192.0.2.30" }
  }
}
mock_provider "http" {
  mock_data "http" {
    defaults = { status_code = 200, response_body = "203.0.113.42\n" }
  }
}

variables {
  region              = "us-east-2"
  aws_account_id      = "000000000000"
  aws_profile         = "offline"
  ssh_public_key_path = "tests/offline.pub"
  ssh_ipv4            = null

  # Use module defaults even when the developer has local overrides.
  instance_type        = null
  root_volume_size_gib = null
}

run "ssh_from_exactly_one_ip" {
  command = apply

  assert {
    condition = (
      length(aws_instance.lab.vpc_security_group_ids) == 1 &&
      contains(aws_instance.lab.vpc_security_group_ids, aws_security_group.lab.id) &&
      length(aws_security_group.lab.ingress) == 1 &&
      alltrue([for rule in aws_security_group.lab.ingress : (
        rule.protocol == "tcp" && rule.from_port == 22 && rule.to_port == 22 &&
        length(rule.cidr_blocks) == 1 && one(rule.cidr_blocks) == "203.0.113.42/32" &&
        try(length(rule.ipv6_cidr_blocks), 0) == 0 &&
        try(length(rule.security_groups), 0) == 0 &&
        try(length(rule.prefix_list_ids), 0) == 0 && rule.self != true
      )])
    )
    error_message = "EC2 must accept only SSH from the detected /32, with no IPv6 or group source."
  }
  assert {
    condition = (
      aws_instance.lab.instance_type == "m7i.large" &&
      aws_instance.lab.cpu_options[0].nested_virtualization == "enabled" &&
      aws_instance.lab.metadata_options[0].http_tokens == "required" &&
      aws_instance.lab.root_block_device[0].volume_type == "gp3" &&
      aws_instance.lab.root_block_device[0].volume_size == 20 &&
      aws_instance.lab.root_block_device[0].encrypted &&
      aws_instance.lab.root_block_device[0].delete_on_termination &&
      aws_subnet.lab.availability_zone == "us-east-2a" &&
      output.instance_id == aws_instance.lab.id &&
      output.public_ip == "192.0.2.30"
    )
    error_message = "Check the default instance, KVM, metadata, root volume, AZ and connection outputs."
  }
}

run "change_source_without_replacing_vm" {
  command = plan
  override_data {
    target = data.http.current_ip[0]
    values = { status_code = 200, response_body = "198.51.100.11\n" }
  }
  override_data {
    target = data.aws_ssm_parameter.ubuntu
    values = { value = "ami-0aaaaaaaaaaaaaaaa" }
  }
  assert {
    condition = (
      one(one(aws_security_group.lab.ingress).cidr_blocks) == "198.51.100.11/32" &&
      length(aws_security_group.lab.ingress) == 1 &&
      output.instance_id == run.ssh_from_exactly_one_ip.instance_id
    )
    error_message = "A new public IP must replace the old rule without replacing the instance."
  }
}

run "explicit_single_ip" {
  command = plan
  variables { ssh_ipv4 = "203.0.113.51" }
  assert {
    condition     = length(data.http.current_ip) == 0 && output.ssh_source == "203.0.113.51/32"
    error_message = "An explicit IPv4 must skip lookup and still be limited to /32."
  }
}

run "no_world_access" {
  command = plan
  variables { ssh_ipv4 = "0.0.0.0/0" }
  expect_failures = [aws_security_group.lab]
}

run "no_ipv6" {
  command = plan
  variables { ssh_ipv4 = "2001:db8::1" }
  expect_failures = [aws_security_group.lab]
}

run "no_private_network" {
  command = plan
  variables { ssh_ipv4 = "192.168.10.9" }
  expect_failures = [aws_security_group.lab]
}

run "reject_multiple_addresses" {
  command = plan
  override_data {
    target = data.http.current_ip[0]
    values = { status_code = 200, response_body = "203.0.113.42\n203.0.113.13" }
  }
  expect_failures = [aws_security_group.lab]
}

run "reject_failed_lookup" {
  command = plan
  override_data {
    target = data.http.current_ip[0]
    values = { status_code = 503, response_body = "Unavailable" }
  }
  expect_failures = [data.http.current_ip[0]]
}

run "larger_root_for_kernel_build" {
  command = plan
  variables { root_volume_size_gib = 50 }
  assert {
    condition     = aws_instance.lab.root_block_device[0].volume_size == 50
    error_message = "The kernel build volume size must be configurable."
  }
}

run "reject_fractional_root_volume" {
  command = plan
  variables { root_volume_size_gib = 20.5 }
  expect_failures = [var.root_volume_size_gib]
}

run "reject_unsupported_instance" {
  command = plan
  variables { instance_type = "t3.micro" }
  expect_failures = [var.instance_type]
}
