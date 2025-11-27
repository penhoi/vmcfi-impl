#!/bin/bash
# ln -sf /where/is/my/elfwriter/switch_ret_nop.py switch_ret_nop.py
make CC="clang" -j40
mv vmlinux vmlinux.orig
python3 ./pwntools/switch_ret_nop.py vmlinux.orig
make CC="clang" -j40 SWTICH_RETNOP=1
