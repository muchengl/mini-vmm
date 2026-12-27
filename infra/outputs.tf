output "instance_id" {
  value = aws_instance.lab.id
}

output "public_ip" {
  description = "Public IPv4 at the last state update. Query EC2 for the live address after a stop/start."
  value       = aws_instance.lab.public_ip
}

output "ssh_source" {
  description = "Only this IPv4 /32 can initiate a connection to TCP 22."
  value       = one(local.ssh_sources)
}
