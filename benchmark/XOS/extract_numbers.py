#!/usr/bin/python3
import os
import sys


def main(szDataFile):
    data = read_number(szDataFile)
    output_numbers(data)


def non_emtpy(arRaw):
    res = []
    for s in arRaw:
        if s == "":
            continue
        res.append(s)
    return res


def read_number(szDataFile):
    mapKArr = {}
    with open(szDataFile, "r") as f:
        for l in f:
            l = l.strip()
            fs = l.split("\t")
            vfs = non_emtpy(fs)
            if len(vfs) == 0:
                continue

            # print(vfs)
            if "Octane Score" in vfs[0]:
                for s in vfs:
                    K, V = s.split(":")
                    V = int(V)
                    ar = mapKArr.get(K, None)
                    if ar is None:
                            mapKArr[K] = [V]
                    else:
                        ar.append(V)
            else:
                if vfs[0].isdigit():
                    for s in vfs:
                        V = int(s)
                        ar = mapKArr.get(K, None)
                        if ar is None:
                            mapKArr[K] = [V]
                        else:
                            ar.append(V)
                        
                else:
                    K = vfs[0]
            #end else   
        #end for   
    return mapKArr
                

def output_numbers(mapData):
    mapLNative = {}
    mapLLBRPMU = {}
    mapWNative = {}
    mapWLBRPMU = {}

    NCAT = 4
    for K, VS in mapData.items():
        tick = 0
        for V in VS:
            idx = tick % NCAT
            if idx == 0:
                ar = mapLNative.get(K, None)
                if ar is None:
                    mapLNative[K] = [V]
                else:
                    ar.append(V)
            elif idx == 1:
                ar = mapLLBRPMU.get(K, None)
                if ar is None:
                    mapLLBRPMU[K] = [V]
                else:
                    ar.append(V)
            elif idx == 2:
                ar = mapWNative.get(K, None)
                if ar is None:
                    mapWNative[K] = [V]
                else:
                    ar.append(V)
            elif idx == 3:
                ar = mapWLBRPMU.get(K, None)
                if ar is None:
                    mapWLBRPMU[K] = [V]
                else:
                    ar.append(V)
            else:
                print("System Error!")
                exit()
            tick += 1
        # end for v
    #end for K, V

    # print(list(mapData.keys()))
    print(list(mapLNative.keys()))
    for K, V in mapLNative.items():
        print(V)
    
    print(list(mapLLBRPMU.keys()))
    for K, V in mapLLBRPMU.items():
        print(V)

    print(list(mapWNative.keys()))
    for K, V in mapWNative.items():
        print(V)
    
    print(list(mapWLBRPMU.keys()))
    for K, V in mapWLBRPMU.items():
        print(V)

if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("Usage: %s number_file" % (sys.argv[0]))
    # else:
    main(sys.argv[1])


