#!/bin/bash

# Install Apache in VPS:
# sudo apt install apache2
# sudo ufw allow 'Apache'

ABTOOL=/usr/bin/ab
if [ ! -f ${ABTOOL} ]; then
    sudo apt install apache2-utils
fi

CUR_DIR=$(pwd)
GUESTIP=192.168.122.162

echo "${ABTOOL} -n 100 -c 10 'http://${GUESTIP}/index.html'"
echo "${ABTOOL} -n 100 -c 10 'http://${GUESTIP}:1088/index.php'"
