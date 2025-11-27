#!/bin/bash

CUR_DIR=$(pwd)
TIME_BIN=/usr/bin/time
PROGRAM_CMDS=run_program_cmds.txt

while read -r line; do
    if [ "$line" == "" ]; then
        continue
    fi
    # echo $line
    # 1. Extract path & file names
    set $line
    FILE_EXEC=$1
    shift
    ALL_OPTIS=$@
    # echo ${FILE_EXEC}
    # echo ${ALL_OPTS}
    THISDIR=$(dirname "$FILE_EXEC")
    THISFILE=$(basename "$FILE_EXEC")

    # 2. Execute benchmark program
    cd ${THISDIR}
    ${TIME_BIN} -- ./${THISFILE} ${ALL_OPTIS} 2>&1 >/dev/null
    cd ${CUR_DIR}

done <${PROGRAM_CMDS}
