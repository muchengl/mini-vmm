# Canonical's regional Ubuntu Server 24.04 LTS amd64 image.
data "aws_ssm_parameter" "ubuntu" {
  name            = "/aws/service/canonical/ubuntu/server/24.04/stable/current/amd64/hvm/ebs-gp3/ami-id"
  with_decryption = false
}

resource "aws_instance" "lab" {
  ami                         = data.aws_ssm_parameter.ubuntu.value
  instance_type               = var.instance_type
  key_name                    = aws_key_pair.lab.key_name
  subnet_id                   = aws_subnet.lab.id
  vpc_security_group_ids      = [aws_security_group.lab.id]
  associate_public_ip_address = true
  depends_on                  = [aws_route_table_association.lab]
  tags                        = { Name = "mini-vmm-dev" }

  cpu_options {
    nested_virtualization = "enabled"
  }

  metadata_options {
    http_endpoint               = "enabled"
    http_tokens                 = "required"
    http_put_response_hop_limit = 1
  }

  root_block_device {
    volume_type           = "gp3"
    volume_size           = var.root_volume_size_gib
    encrypted             = true
    delete_on_termination = true
  }

  user_data = file("${path.module}/cloud-init.yaml")

  lifecycle {
    # IP updates should never replace the VM just because Canonical published a new AMI.
    ignore_changes = [ami]
  }
}
