#!/bin/bash

#Download linux-kernel
if [ ! -d linux-kernel ] ; then
	wget https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/snapshot/linux-5.12.10.tar.gz
	tar -xzvf linux-5.12.10.tar.gz
	mv linux-5.12.10 linux-kernel
fi

#Patch linux-kernel
cd linux-kernel-patch
bash do_patch.sh
cd ..

#Configure Kernel
cp -v /boot/config-$(uname -r) .config
bash scripts/config --set-str CONFIG_SYSTEM_TRUSTED_KEYS ""
make menuconfig

#Build from Scratch
make bindeb-pkg
cd ..
#sudo dpkg -i *.deb
