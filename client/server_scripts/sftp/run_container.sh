sudo docker run -d \
--log-driver none \
--restart always \
-p $SFTP_PORT:22/tcp \
--mount type=bind,source=$DOCKERFILE_FOLDER/users.conf,target=/etc/sftp/users.conf,readonly \
--name $CONTAINER_NAME \
$CONTAINER_NAME
