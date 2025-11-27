#!/bin/bash
cp Makefile 		../linux-kernel/Makefile
cp do_make.sh 		../linux-kernel/do_make.sh
cp archx86/Makefile	../linux-kernel/arch/x86/Makefile
cp archx86/retpoline.S	../linux-kernel/arch/x86/lib/retpoline.S
cp archx86/vmlinux.lds.S	../linux-kernel/arch/x86/kernel/vmlinux.lds.S
