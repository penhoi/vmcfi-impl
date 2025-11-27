
CONFIG_MODULE_SIG=n

KDIR = /home/yph/Projects/VMCFI/system/linux-6.5/debian/linux-headers/usr/src/linux-headers-6.5.0+
obj-m := kvmcfi-profiler.o
kvmcfi-profiler-objs := lkm_main.o lkm_vfs.o vmcs_msrconfig.o ../com/rcdbuf.o

M := make -C ${KDIR} M=`pwd`


all: 
	${M} modules


modules_install:
	${M} modules_install


clean:
	${M} clean
