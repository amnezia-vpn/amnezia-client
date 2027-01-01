CUR_USER=$(whoami 2>/dev/null || echo $HOME | sed 's/.*\///');\
sudo mkdir -p $DOCKERFILE_FOLDER;\
sudo chown $CUR_USER $DOCKERFILE_FOLDER;\
if ! sudo docker network ls | grep -q amnezia-dns-net; then sudo docker network create \
  --driver bridge \
  --subnet=172.29.172.0/24 \
  --opt com.docker.network.bridge.name=amn0 \
  amnezia-dns-net;\
fi;\
if [ -d /etc/systemd ] && ! grep -q "^SystemMaxUse=" /etc/systemd/journald.conf 2>/dev/null; then \
  sudo mkdir -p /etc/systemd/journald.conf.d;\
  printf "[Journal]\nSystemMaxUse=100M\n" | sudo tee /etc/systemd/journald.conf.d/99-amnezia.conf >/dev/null;\
  sudo systemctl restart systemd-journald || true;\
fi
