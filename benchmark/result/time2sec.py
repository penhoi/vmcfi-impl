#!/usr/bin/python
import os
import sys


def read_timelog(szFile):
    """
133.86user 0.77system 2:14.83elapsed 99%CPU (0avgtext+0avgdata 7276maxresident)k
2744inputs+10688outputs (8major+835minor)pagefaults 0swaps
"""
    with open(szFile, "r") as f:
        for l in f:
            if "elapsed" not in l:
                continue
            l = l.strip()

            fs = l.split()
            if len(fs) < 4:
                continue

            if "elapsed" not in fs[2]:
                continue

            tt = fs[2][:-7]
            # print(tt)
            date2sec(tt)


def date2sec(szTime):
    fs = szTime.split(":")
    t = 0.0
    if len(fs) == 2:
        t = int(fs[0]) * 60 + float(fs[1])
    elif len(fs) == 1:
        t = float(fs[0])
    else:
        print("Unexpected time!")

    print(t)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("Usage: %s time_log_file" % (sys.argv[0]))
    else:
        read_timelog(sys.argv[1])
