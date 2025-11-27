#!/bin/bash

CUR_DIR=$(pwd)
# GUESTIP=192.168.122.162
GUESTIP=172.20.32.32

# server side configuration
SQL_CMD=cmd.sql
PASSWD=vpscfi
if [ ! -f ${SQL_CMD} ]; then
    echo """
In mysql.conf.d/mysqld.cnf configuration file, comment the following line:
bind-address = 127.0.0.1
"""

    echo """
CREATE USER IF NOT EXISTS 'vpscfi'@'172.20.32.*' IDENTIFIED BY '${PASSWD}';
DROP DATABASE IF EXISTS mysqlslap;
CREATE DATABASE mysqlslap;
GRANT ALL PRIVILEGES on mysqlslap.* TO vpscfi@'172.20.32.*';
""" >${SQL_CMD}

    echo "sudo mysql < ${SQL_CMD}"
fi

echo "mysqlslap -a --concurrency=100 --number-of-queries 1000 --iterations=5 -uvpscfi -p${PASSWD} --host=${GUESTIP}"
