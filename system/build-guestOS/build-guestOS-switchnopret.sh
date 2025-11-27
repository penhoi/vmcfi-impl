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

#Build linux-kernel
make CC="clang" defconfig
make CC="clang" kvm_guest.config
echo """
CONFIG_KCOV=y
CONFIG_DEBUG_INFO=y
CONFIG_KASAN=y
CONFIG_KASAN_INLINE=y
CONFIG_CONFIGFS_FS=y
CONFIG_SECURITYFS=y
CONFIG_CMDLINE_BOOL=y
CONFIG_CMDLINE=\"net.ifnames=0\"
""" >> .config
make CC="clang" olddefconfig

ln -sf `pwd`/../elf-rewritter/pwntools ./linux-kernel/pwntools
cd linux-kernel
bash do_make.sh
cd ..


#Create root filesystem
sudo apt install -y debootstrap debian-archive-keyring
mkdir rootfs && cd rootfs
wget https://raw.githubusercontent.com/google/syzkaller/master/tools/create-image.sh -O create-image.sh
chmod +x create-image.sh
sed -i "s=DEBOOTSTRAP_PARAMS=DEBOOTSTRAP_PARAMS https://mirrors.aliyun.com/debian=" create-image.sh
./create-image.sh


#Run GuestVM
qemu-system-x86_64 -m 4096 -smp 4 -enable-kvm \
-cpu host,migratable=off \
-chardev socket,id=SOCKSYZ,server=on,wait=off,host=localhost,port=51727 \
-mon chardev=SOCKSYZ,mode=control -display none -serial stdio -no-reboot -name MYVM \
-device virtio-rng-pci \
-device e1000,netdev=net0 \
-netdev user,id=net0,restrict=on,hostfwd=tcp:127.0.0.1:1569-:22 \
-hda ./rootfs/stretch.img -snapshot \
-kernel ./linux-kernel/arch/x86/boot/bzImage \
-append "root=/dev/sda console=ttyS0 nokaslr"
