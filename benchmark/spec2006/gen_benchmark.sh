#!/bin/bash

CUR_DIR=$(pwd)
SPEC_ROOT=$HOME/Projects/SPEC_CPU2006v1.2
BULD_SCRIPT=build-vallina-spec.sh

# # 1. Build source code and collect execution commands
# cp ${BULD_SCRIPT} ${SPEC_ROOT}
# cd ${SPEC_ROOT}
# bash ${BULD_SCRIPT} vmcfi ref all_cpp | tee info.txt

# # 2. Copy working directory to ${CUR_DIR}/
# RUN_DIR_LIST=run_dirs.txt
# # find ${SPEC_ROOT}/benchspec/CPU2006 -name "run" -type d >${RUN_DIR_LIST}
# find benchspec/CPU2006 -name "run" -type d >${RUN_DIR_LIST}

# rm -rf ${CUR_DIR}/benchspec
# while read -r line; do
#     # echo $line
#     cp -rf --parent $line ${CUR_DIR}/
# done <${RUN_DIR_LIST}

# # 3. collect execution commands
SPECCMD_LIST=speccmd_list.txt
PROGRAM_CMDS=run_program_cmds.txt
cd ${CUR_DIR}/
echo >${PROGRAM_CMDS}
find . -name speccmds.cmd >${SPECCMD_LIST}

while read -r line; do
    # echo $line
    grep ref_vmcfi $line | grep "_base.vmcfi" | awk -F"/" '{print $3}' >tmp.txt
    while read -r lcnt; do
        THISDIR=$(dirname "$line")
        echo "$THISDIR/$lcnt" >>${PROGRAM_CMDS}
    done <tmp.txt
    rm -rf tmp.txt

done <${SPECCMD_LIST}
