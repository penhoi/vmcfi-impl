#!/bin/bash
#
# All-in-one SPEC2006 handling script.
#

SPEC_ROOT=$HOME/Projects/SPEC_CPU2006v1.2
CLANG_ROOT=

##############################################################################

# Make sure to use spec version 1.2 (SPEC_CPU2006v1.2).
# Run this script like this:
# $./run_this_script.sh TAG size benchmarks...
# TAG:      Any word. If you use different TAGS you can runs several builds in parallel.
# size:     Be test, train or ref. test is a small data set, train is medium, ref is large.
# benchmarks:   To run all C tests use all_c, for C++ use all_cpp.
# To run integer tests use int, for floating point use fp.

NAME=$1
shift
SIZE=$1
shift

# ulimit -s 8092

SPEC_J=40
NUM_RUNS=3
# CC=$CLANG_ROOT/bin/clang
# CXX=$CLANG_ROOT/bin/clang++
CC=gcc
CXX=g++
FC=gfortran
BIT=${BIT:-64}
OPT_LEVEL=${OPT_LEVEL:-"-O2"}
rm -rf config/$NAME.*
if [ -z "$FC" ]; then
    FC=echo
fi

DEPRESS_WARN="-Wno-unused-command-line-argument -Wno-reserved-user-defined-literal"
COMMON_FLAGS="-m$BIT ${DEPRESS_WARN}"
CC="$CC    -std=gnu89 ${COMMON_FLAGS}"
CXX="$CXX  -std=c++98 ${COMMON_FLAGS}"
FC="$FC     $COMMON_FLAGS"

cat <<EOF >config/$NAME.vallina.cfg
monitor_wrapper = $SPEC_WRAPPER  \$command
monitor_specrun_wrapper = $SPECRUN_WRAPPER  \$command
ignore_errors = yes
tune          = base
ext           = $NAME.vallina
output_format = asc, Screen
reportable    = 1
teeout        = yes
teerunout     = yes
strict_rundir_verify = no
makeflags = -j$SPEC_J

default=default=default=default:
CC  = $CC
CXX = $CXX
EXTRA_LIBS = $EXTRA_LIBS
FC         = $FC

default=base=default=default:
COPTIMIZE   = $OPT_LEVEL
CXXOPTIMIZE = $OPT_LEVEL

default=base=default=default:
PORTABILITY = -DSPEC_CPU_LP64

400.perlbench=default=default=default:
CPORTABILITY= -DSPEC_CPU_LINUX_X64

462.libquantum=default=default=default:
CPORTABILITY= -DSPEC_CPU_LINUX

483.xalancbmk=default=default=default:
CXXPORTABILITY= -DSPEC_CPU_LINUX -include string.h

447.dealII=default=default=default:
CXXPORTABILITY= -include string.h -include stdlib.h -include cstddef

481.wrf=default=default=default:
CPORTABILITY   = -DSPEC_CPU_CASE_FLAG -DSPEC_CPU_LINUX
EOF

pwd
. shrc

#Disable CPU idle states
# sudo cpupower idle-set -D 1

# Build source code && setup running directory
# runspec -c $NAME.vallina.cfg --action build -I -l --size $SIZE -n 1 $@
runspec -c $NAME.vallina.cfg --action setup -I -l --size $SIZE -n 1 $@

# setup running directory && output running commands
# runspec -c $NAME.vallina.cfg --nobuild --fake --action run -I -l --size $SIZE -n 1 $@

# Run
# runspec -c $NAME.vallina.cfg -a onlyrun -I -l --size $SIZE -n 5 $@
