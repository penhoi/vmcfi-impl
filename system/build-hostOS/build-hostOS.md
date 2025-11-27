## 1. Get Source Code

Get source code of linux-kernel.

```shell
if [ ! -d linux-5.12.10 ] ; then
	wget https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/snapshot/linux-5.12.10.tar.gz
	tar -xzvf linux-5.12.10.tar.gz
fi
cd linux-5.12.10
git init
git add .
git commit -m "untar linux-5.12.10.tar.gz"
```

## 2. Install Required Packages
There are some software dependencies, you can checkout [Buildkernel](https://phoenixnap.com/kb/build-linux-kernel) for more details.

Install additional packages before building a kernel. To do so, run this command:

```shell
sudo apt-get install git fakeroot build-essential ncurses-dev xz-utils libssl-dev bc flex libelf-dev bison dwarves
```

## 3. Configure Kernel

```shell
$ cp -v /boot/config-$(uname -r) .config
$ scripts/config --set-str CONFIG_SYSTEM_TRUSTED_KEYS ""
$ make menuconfig
```

## 4. Build from Scratch


```shell
$ make bindeb-pkg
$ cd ..
$ sudo dpkg -i *.deb
```

