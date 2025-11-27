obj-m := enable-lbr.o
enable-lbr-objs := module_main.o
CFLAGS_module_main.o += -g -O0

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean
