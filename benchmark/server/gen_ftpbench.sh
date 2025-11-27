#!/bin/bash

UBUNTUISO=UBUNTU2204.iso
CRHOME=googlechrome.deb

if [ ! -f ${UBUNTUISO} ]; then
    wget https://mirror.nju.edu.cn/ubuntu-releases/22.04.1/ubuntu-22.04.1-desktop-amd64.iso
    mv ubuntu-22.04.1-desktop-amd64.iso ${UBUNTUISO}
fi

if [ ! -f ${CRHOME} ]; then
    wget https://dl.google.com/linux/direct/google-chrome-stable_current_amd64.deb
    mv google-chrome-stable_current_amd64.deb ${CRHOME}
fi

CUR_DIR=$(pwd)
GUESTIP=172.20.32.144
PUTPKG1=${CRHOME}
PUTPKG2=${CRHOME}

echo """
open ${GUESTIP}
user yph yph
binary
lcd ${CUR_DIR}
delete ${PUTPKG1}
put ${PUTPKG1}
bye
""" >upload_stress.cmd
echo "ftp -n -v <upload_stress.cmd | tee ftpbench.log"

echo """
open ${GUESTIP}
user yph yph
binary
lcd ${CUR_DIR}
!rm delpkg1
get ${PUTPKG1} delpkg1
bye
""" >download_stress.cmd
echo "ftp -n -v <download_stress.cmd | tee -a ftpbench.log"
