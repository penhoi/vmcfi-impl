#!/bin/bash
# ln -sf /where/is/linuxkernel linuxkernel

# patch the kernel
cd linuxkernel-patch
bash do_patch.sh
exit

# Build the kernel
cd linuxkernel
# ln -sf /where/is/my/elfwriter/switch_ret_nop.py switch_ret_nop.py
make -j60
mv vmlinux vmlinux.orig
python3 switch_ret_nop.py vmlinux.orig
make SWTICH_RETNOP=1
exit
