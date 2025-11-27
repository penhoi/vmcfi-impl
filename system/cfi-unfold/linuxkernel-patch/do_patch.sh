#!/bin/bash
# ln -sf /where/is/linuxkernel linuxkernel
cp Makefile		../linuxkernel
cp archx86/Makefile	../linuxkernel/arch/x86/Makefile
cp archx86/retpoline.S	../linuxkernel/arch/x86/lib/retpoline.S
