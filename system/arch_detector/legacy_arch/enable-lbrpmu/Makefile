obj-m := enable_lbrpmu.o
enable-lbr-objs := enable_lbrpmu.o
CFLAGS_module_main.o += -g -O0

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
