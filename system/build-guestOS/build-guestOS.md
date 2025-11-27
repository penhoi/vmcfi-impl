# Setup Guest-OS

   

## 1. Build Target Kernel

Get source code of Linux-kernel.

```shell
if [ ! -d linux-5.12.10 ] ; then
	wget https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/snapshot/linux-5.12.10.tar.gz
	tar -xzvf linux-5.12.10.tar.gz
fi
```

Install additional packages before building a kernel. To do so, run this command:

```shell
sudo apt-get install git fakeroot build-essential ncurses-dev xz-utils libssl-dev bc flex libelf-dev bison
```



## Configure the build system.

```shell
$ cd $KERNEL
$ make CC="clang" defconfig
$ make CC="clang" kvm_guest.config
$ vim .config
# disable stack protector.
# CONFIG_STACKPROTECTOR is not set
# CONFIG_STACKPROTECTOR=y
# CONFIG_STACKPROTECTOR_STRONG=y

# Required for Debian Stretch
CONFIG_CONFIGFS_FS=y
CONFIG_SECURITYFS=y

# Disabling the Predictable Network Interface Names mechanism
CONFIG_CMDLINE_BOOL=y
CONFIG_CMDLINE="net.ifnames=0"

$ make CC="clang" olddefconfig
```

Build the target kernel.

```shell
$ make CC="clang" -j4
```



## 2. Create a Root Filesystem

Create a root file system to run the kernel.

```shell
# Install prerequesit software
$ sudo apt install -y debootstrap debian-archive-keyring

$ mkdir $IMAGE && cd $IMAGE/
$ wget https://raw.githubusercontent.com/google/syzkaller/master/tools/create-image.sh -O create-image.sh
$ chmod +x create-image.sh

# Use the aliyun mirror site for fast downloading
$ git diff /create-image.sh
- sudo debootstrap $DEBOOTSTRAP_PARAMS
+ sudo debootstrap $DEBOOTSTRAP_PARAMS https://mirrors.aliyun.com/debian

$ ./create-image.sh
$ ls
chroot  create-image.sh  stretch.id_rsa  stretch.id_rsa.pub  stretch.img
```



## 3. Verify that the target kernel and root filesystem can work together in QEMU

```shell
$ qemu-system-x86_64 -m 4096 -smp 4 -enable-kvm \
-cpu host,migratable=off \
-chardev socket,id=SOCKSYZ,server=on,wait=off,host=localhost,port=51727 \
-mon chardev=SOCKSYZ,mode=control -display none -serial stdio -no-reboot -name MYVM \
-device virtio-rng-pci \
-device e1000,netdev=net0 \
-netdev user,id=net0,restrict=on,hostfwd=tcp:127.0.0.1:1569-:22 \
-hda ./rootfs/stretch.img -snapshot \
-kernel ./linux-kernel/arch/x86/boot/bzImage \
-append "root=/dev/sda console=ttyS0"
```

