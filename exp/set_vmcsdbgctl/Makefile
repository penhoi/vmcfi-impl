
CONFIG_MODULE_SIG=n

KDIR = /lib/modules/`uname -r`/build
obj-m := setdbgctl.o
M := make -C ${KDIR} M=`pwd`

CFLAGS_probe-guestpt.o := -DTRACE_INCLUDE_PATH=${M}


all:
	${M} modules

modules_install:
	${M} modules_install

clean:
	${M} clean
