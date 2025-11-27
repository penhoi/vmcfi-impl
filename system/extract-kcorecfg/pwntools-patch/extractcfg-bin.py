#!/usr/bin/python3
from ctypes import sizeof
import struct
import os
import sys
import os
import sys
from collections import namedtuple
from ctypes import c_int
from pwn import *


def extract_fentries(fname_bin):
    ObjElf = ELF(fname_bin)
    fentries = []
    # for _nm, func in ObjElf.functions.items():
    for _addr, func in ObjElf.mapAddr2Func.items():
        print(func.name, hex(func.address), func.size)
        if func.size == 0:
            continue
        nm = func.name
        vas = func.address
        fentries.append((vas, nm))

    # end for
    fentries.sort()
    return [fentries]


def extract_cfg(fname_bin):
    '''
    # disassembly fname_bin
    # objdump -dz  --insn-width=16
    # ffffffff81000007:       e8 d4 00 00 00
    '''
    fname_asm = fname_bin + ".s"
    if not os.path.isfile(fname_asm):
        cmd = "objdump -dz  --insn-width=16 " + fname_bin + " > " + fname_asm
        os.system(cmd)
    if not os.path.isfile(fname_asm):
        print("Failed to disassemble file: " + fname_bin)
        os._exit(1)
    
    TAB_LEN = 1
    MAX_ADDR_LEN = 16
    HEX_VAL_LEN = TAB_LEN * 2 + 16 * 3

    allcalls = []
    indcalls = []
    nxtcalls = []
    alljumps = []
    indjumps = []
    nearrets = []
    alllines = []
    with open(fname_asm, "r") as f:
        for l in f:
            if len(l) < MAX_ADDR_LEN + HEX_VAL_LEN:  # not code line
                continue
            comn = l.find(":")
            if comn == -1 or comn > MAX_ADDR_LEN:  # not code line
                continue
            alllines.append(l.strip())
        # end for
    # end while

    tick = 0
    while tick < len(alllines):
        l = alllines[tick]
        comn = l.find(":")
        addr = int(l[:comn], 16)

        # skip hex vlaues
        assembly = l[comn+1+HEX_VAL_LEN:]

        # Get the instr
        com = assembly.find("#")
        if com == -1:
            insn = assembly.strip()
        else:
            insn = (assembly[:com]).strip()

        # parsing instruction
        fs = insn.split()
        if len(fs) == 1:
            opcode = fs[0]
            if opcode == "retq":
                nearrets.append((addr, insn))
        elif len(fs) == 2:
            opcode = fs[0]
            oprand = fs[1]
            if opcode == "callq":
                allcalls.append((addr, insn))
                if oprand[0] == "*":
                    indcalls.append((addr, insn))

                nxtl = alllines[tick+1]
                nxtcomn = nxtl.find(":")
                nxtaddr = int(nxtl[:nxtcomn], 16)
                nxtasm = nxtl[nxtcomn+1+HEX_VAL_LEN:]
                nxtcalls.append(((nxtaddr, nxtasm)))

            elif opcode == "jmpq":
                alljumps.append((addr, insn))
                if oprand[0] == "*":
                    indjumps.append((addr, insn))

            elif opcode == "repz" and oprand == "retq":
                nearrets.append((addr, insn))
        # end if len(fs) == 1:
        tick += 1

        # end for
    # end while
    return [allcalls, indcalls, nxtcalls, alljumps, indjumps, nearrets]


def gen_cficfg(branch_vectors):
    _allcalls, indcalls, nxtcalls, _alljumps, indjumps, nearrets, fentries = branch_vectors
    print("_allcalls list:")
    for e in _allcalls:
        print(hex(e[0]), e[1])

    print("indcalls list:")
    for e in indcalls:
        print(hex(e[0]), e[1])

    print("nxtcalls list:")
    for e in nxtcalls:
        print(hex(e[0]), e[1])

    print("_alljumps list:")
    for e in _alljumps:
        print(hex(e[0]), e[1])

    print("indjumps list:")
    for e in indjumps:
        print(hex(e[0]), e[1])

    print("nearrets list:")
    for e in nearrets:
        print(hex(e[0]), e[1])

    print("fentries list:")
    for e in fentries:
        print(hex(e[0]), e[1])

    addr_indcalls = [a for (a, _b) in indcalls]
    len_indcalls = len(addr_indcalls)
    st_indcalls, sz_indcalls = vector2struct(addr_indcalls)

    addr_indjumps = [a for (a, _b) in indjumps]
    len_indjumps = len(addr_indjumps)
    st_indjumps, sz_indjumps = vector2struct(addr_indjumps)

    addr_nearrets = [a for (a, _b) in nearrets]
    len_nearrets = len(addr_nearrets)
    st_nearrets, sz_nearrets = vector2struct(addr_nearrets)

    addr_fentries = [a for (a, _b) in fentries]
    len_fentries = len(addr_fentries)
    st_fentries, sz_fentries = vector2struct(addr_fentries)

    addr_nxtcalls = [a for (a, _b) in nxtcalls]
    len_nxtcalls = len(addr_nxtcalls)
    st_nxtcalls, sz_nxtcalls = vector2struct(addr_nxtcalls)

    section_fmt = '16s'+'QQ' * 5
    sz_header = struct.calcsize(section_fmt)
    oft_indcalls = sz_header
    oft_indjumps = oft_indcalls + sz_indcalls
    oft_nearrets = oft_indjumps + sz_indjumps
    oft_fentries = oft_nearrets + sz_nearrets
    oft_nxtcalls = oft_fentries + sz_fentries

    sections = []
    sections += [oft_indcalls, len_indcalls]
    sections += [oft_indjumps, len_indjumps]
    sections += [oft_nearrets, len_nearrets]
    sections += [oft_fentries, len_fentries]
    sections += [oft_nxtcalls, len_nxtcalls]
    header = struct.pack(section_fmt, b"CFICFG", *sections)

    with open("cficfg.bin", "wb") as f:
        f.write(header)
        f.write(st_indcalls)
        f.write(st_indjumps)
        f.write(st_nearrets)
        f.write(st_fentries)
        f.write(st_nxtcalls)


def vector2struct(vec):
    # Aligned to 64 bytes boundary, len is around to 8 elements
    len_vec = len(vec)
    tick = 8 - (len_vec % 8)
    for i in range(0, tick):
        vec.append(0)

    s = struct.pack('Q'*len(vec), *vec)
    n = struct.calcsize('Q'*len(vec))
    return s, n


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("%s executable-file" % sys.argv[0])
        sys.exit(0)

    fexec = sys.argv[1]
    ents = extract_fentries(fexec)
    tups = extract_cfg(fexec)
    tups += ents
    print(ents)
    gen_cficfg(tups)
