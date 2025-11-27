
CONFIG_MODULE_SIG=n

KDIR = /lib/modules/`uname -r`/build
obj-m := lbrpmu-cfi.o lbrpmu-sampling.o
lbrpmu-cfi-objs := dev.o lbrpmu.o
lbrpmu-sampling-objs := dev.o lbrpmu_sampling.o

M := make -C ${KDIR} M=`pwd`

CFLAGS_probe-guestpt.o := -DTRACE_INCLUDE_PATH=${M}


all: driver
	${M} modules


modules_install:
	${M} modules_install


checker: checker.cpp
	g++ -o checker checker.cpp -DSELF_TEST


driver: driver.c checker.cpp
	gcc -c driver.c
	g++ -c checker.cpp
	g++ -o driver driver.o checker.o -lpthread


clean:
	${M} clean
	rm -rf driver
