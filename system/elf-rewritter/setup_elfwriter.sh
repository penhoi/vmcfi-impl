#!/bin/bash

## 1. ELF-writer is based on pwntools
if [ ! -d pwntools ]; then
	git clone https://github.com/Gallopsled/pwntools.git
	git checkout -b V47 4.7.0
fi

## 2. Software dependencies
pip3 install pysocks
pip3 install colored_traceback
pip3 install serial
pip3 install psutil
pip3 install pyelftools
pip3 install intervaltree

## 3. Patch pwntools
cd pwntools-patch
bash do_patch.sh


