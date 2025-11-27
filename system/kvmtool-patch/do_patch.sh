#!/bin/bash

ln -sf `pwd`/Makefile	../kvmtool/Makefile

ln -sf `pwd`/kvm.h	../kvmtool/include/kvm/kvm.h
ln -sf `pwd`/kvm-cpu.h	../kvmtool/include/kvm/kvm-cpu.h
ln -sf `pwd`/kvm-cpu.c	../kvmtool/kvm-cpu.c

ln -sf `pwd`/x86/kvm-cpu-arch.h ../kvmtool/x86/include/kvm/kvm-cpu-arch.h
ln -sf `pwd`/x86/kvm-cpu.c  	../kvmtool/x86/kvm-cpu.c
ln -sf `pwd`/x86/intelpt.c  	../kvmtool/x86/intelpt.c

ln -sf `pwd`/hw/i8042.c 	../kvmtool/hw/i8042.c




