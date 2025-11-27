# Use LBRPMU-CFI to protect kernel

## Part 1: In Guest VM

### 1. Configure guest machine

This tool-chain needs to extract CFG from guest kernel. Therefore, we need to install some tools inside the guest kernel.

```shell
$ sudo apt install openssh-server
$ sudo apt install net-tools
$ ifconfig 	#192.168.122.193
```



## Part 2: In Host Machine

### 1. Compile & use PERF tool

```shell
$ cd ./tool/perf
$ make
```

### 2. Dump guest kernel

```shell
$ mkdir vm0
$ sshfs -o direct_io root@192.168.122.193:/ vm0  -o debug
$ ./perf buildid-cache -v --kcore vm0/proc/kcore
```

### 3.  Extract CFG

```shell
$ ln -sf ~/.debug/[kernel.kcore]/xxx host
$ objdump -dz --insn-width=16 host/kcore > kcore.s
$ python gencfg.py host/kallsyms kcore.s #generate cficfg.bin
```

### 4. Apply LBRPMU-cfi

```shell
$ make WERROR=0
$ sudo insmod lbrpmu-cfi.ko
$ ./driver cficfg.bin
```