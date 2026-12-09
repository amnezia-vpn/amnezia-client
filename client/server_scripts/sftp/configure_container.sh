for _ in $(seq 1 30); do [ -s /etc/ssh/ssh_host_ed25519_key.pub ] && break; sleep 1; done
cat /etc/ssh/ssh_host_ed25519_key.pub
