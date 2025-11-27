import os,sys
from collections import namedtuple
from ctypes import c_int
from pwn import *


II = namedtuple("II", "addr size prev")
nearrets = {}
allinsns = {}

def locate_ret_instrs(elf_file_name):
    '''
    # assembly file format
    # objdump -dz  --insn-width=16
    # ffffffff81000007:       e8 d4 00 00 00
    '''
    # Disassemlby
    asm_file_name = elf_file_name + ".s"
    if not os.path.isfile(asm_file_name):
        cmd = "objdump -dz  --insn-width=16 " + elf_file_name + " > " + asm_file_name
        if os.system(cmd) != 0 :
            print("Failed to execute:" + cmd)
            sys.exit

    # Extract asm code lines
    TAB_LEN = 1
    MAX_ADDR_LEN = 16
    HEX_VAL_LEN = TAB_LEN * 2 + 16 * 3


    alllines = []
    with open(asm_file_name, "r") as f:
        for l in f:
            if len(l) < HEX_VAL_LEN:  # not code line
                continue
            comn = l.find(":")
            if comn == -1 or comn > MAX_ADDR_LEN:  # not code line
                continue
            alllines.append(l.strip())
        # end for
    # end while

    tick = 0
    preAddr = 0
    while tick < len(alllines):
        l = alllines[tick]
        colon = l.find(":")
        addr = int(l[:colon], 16)

        # skip hex vlaues
        hexbytes = (l[colon+1:colon+1+HEX_VAL_LEN]).strip()
        assembly = (l[colon+1+HEX_VAL_LEN:]).strip()

        # Get the instr
        comma = assembly.find("#")
        if comma == -1:
            insn = assembly.strip()
        else:
            insn = (assembly[:comma]).strip()

        # parsing instruction
        fs = insn.split()
        opcode = fs[0]
        if opcode == "reqz" and len(fs) > 1:
            opcode = fs[1]

        bs = hexbytes.split()
        if opcode == "retq":
            retii = II(addr, len(bs), preAddr)
            nearrets[addr] = retii

        akii = II(addr, len(bs), preAddr)
        allinsns[addr] = akii
        # end if opcode == "retq":
        tick += 1
        preAddr = addr

        # end for
    # end while


def extract_nop_info(file_name):
    ObjElf = ELF(file_name)
    mapVA2FUNC = {}

    # for _nm, func in ObjElf.functions.items():
    for _addr, func in ObjElf.mapAddr2Func.items():
        print(func.name, hex(func.address), func.size)
        if func.size == 0:
            continue

        vas = func.address
        mapVA2FUNC[vas] = func
    #end for
    vecFunVA = list(mapVA2FUNC.keys())
    vecFunVA.sort()

    # check nops
    f1 = mapVA2FUNC[vecFunVA[0]]
    cnt = 1
    while cnt < len(mapVA2FUNC):
        f2 = mapVA2FUNC[vecFunVA[cnt]]
        nopVA = f1.address + f1.size
        nopSZ = f2.address - nopVA
        print(f1.name, hex(f1.address), nopSZ)

        # do some work
        bRetNOP = False
        if nopSZ > 32:
            print("Big nop chunk may due to wrong function boundary identification")
        elif nopSZ < 5:
            print("Small nop chunk is useless")
        else:
            nopI = allinsns.get(nopVA, None)
            if nopI is not None:
                prevVA = nopI.prev
                retI = nearrets.get(prevVA, None)
                if retI is not None:
                    switch_ret_nop(ObjElf, retI, nopI, nopSZ)
        #end if nopSZ > 32:

        # new cycle
        f1 = f2
        cnt += 1
    #end while

    ObjElf.save(file_name+".nopret")

def switch_ret_nop(ObjElf, retI, nopI, nopSZ):
    '''
    0F 1F 40 00H                   NOP DWORD ptr [EAX + 00H]
    0F 1F 44 00 00H                NOP DWORD ptr [EAX + EAX*1 + 00H]
    66 0F 1F 44 00 00H             NOP DWORD ptr [AX + AX*1 + 00H]

    5b                   	pop    %rbx
    5d                   	pop    %rbp
    41 5e                	pop    %r14
    41 5f                	pop    %r15
    f3 c3                	repz retq
    eb c3                	jmp    xxx
    '''
    global swtich_count
    retVA = retI.addr
    retSZ = retI.size
    if retSZ == 1:
        retBytes = ObjElf.u8(retVA)
    elif retSZ == 2:
        retBytes = ObjElf.u16(retVA)
    else:
        print("Unexpected RET instruction @", hex(retVA))
        return

    # fix nops
    addr = nopI.addr
    sz = nopI.size
    while sz < 5:
        i = allinsns.get(addr+sz, None)
        if i is None:
            print("Unexpected NOP instruction @", hex(addr+sz))
            return
        sz += i.size
    #end while
    padSZ = sz - 5

    # patching
    ObjElf.p32(retVA, 0x00441F0F)
    ObjElf.p8(retVA+4, 0x00)

    if retSZ == 1:
        ObjElf.p8(retVA+5, retBytes)
    elif retSZ == 2:
        ObjElf.p16(retVA+5, retBytes)

    #pading
    padAddr = retVA+5+retSZ
    while padSZ >= 4:
        ObjElf.p32(padAddr, 0x00401F0F)
        padAddr += 4
        padSZ -= 4
    while padSZ >= 2:
        ObjElf.p16(padAddr, 0x9066)
        padAddr += 2
        padSZ -= 2
    while padSZ >= 1:
        ObjElf.p8(padAddr, 0x90)
        padAddr += 1
        padSZ -= 1

if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(sys.argv[0], "elf-file-name")
    else:
        locate_ret_instrs(sys.argv[1])
        extract_nop_info(sys.argv[1])
