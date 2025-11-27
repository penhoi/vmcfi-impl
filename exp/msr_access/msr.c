#define _GNU_SOURCE /* See feature_test_macros(7) */
#include "msr-index.h"
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

// File handler to /dev/msr
int msr_fd;

enum MSR_CMD {
    RD_CMD = 0,
    WR_CMD = 1,
    NO_CMD = 2,
};
#define TRUE 1
#define FALSE 0

u_int64_t read_msr(u_int64_t idx)
{
    u_int64_t ret;
    off_t oft = lseek(msr_fd, idx, SEEK_SET);
    size_t n = read(msr_fd, &ret, 8);
    if (n != 8) {
        perror("Unable to read /dev/cpu/0/msr\n");
    }
    return ret;
}

void write_msr(u_int64_t idx, u_int64_t val)
{
    off_t oft = lseek(msr_fd, idx, SEEK_SET);
    size_t n = write(msr_fd, &val, 8);
    if (n != 8) {
        perror("Unable to read /dev/cpu/0/msr\n");
    }
}

u_int64_t str_to_ul(const char* nptr)
{
    int base = 10;
    u_int64_t idx;

    if (nptr[0] == '0' && (nptr[1] == 'x' || nptr[1] == 'X'))
        base = 16;
    else
        base = 10;
    idx = strtoul(nptr, NULL, base);
    return idx;
}

void help_menu(const char* name)
{
    printf("help_menu:\n");
    printf("\t%s RDMSR index\n", name);
    printf("\t%s WRMSR index val\n", name);
}

int main(int argc, char* argv[])
{
    if (argc < 3) {
        help_menu(argv[0]);
        exit(1);
    }

    enum MSR_CMD cmd = NO_CMD;
    char* szCmd = argv[1];
    u_int64_t idx = 0;
    u_int64_t val = 0;

    if (strcasecmp(szCmd, "RDMSR") == 0) {
        cmd = RD_CMD;
        idx = str_to_ul(argv[2]);
    } else if ((strcasecmp(szCmd, "WRMSR") == 0) && (argc == 4)) {
        cmd = WR_CMD;
        idx = str_to_ul(argv[2]);
        val = str_to_ul(argv[3]);
    } else {
        help_menu(argv[0]);
        exit(1);
    }

    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(0, &set);

    int ret = sched_setaffinity(0, sizeof(cpu_set_t), &set);
    if (ret) {
        fprintf(stderr, "Unable to set affinity.\n");
        exit(1);
    }

    msr_fd = open("/dev/cpu/0/msr", O_RDWR);
    if (msr_fd < 0) {
        fprintf(stderr, "Unable to open /dev/cpu/0/msr\n");
        exit(1);
    }

    switch (cmd) {
    case RD_CMD:
        val = read_msr(idx);
        printf("MSR[0x%lx] = %016lx\n", idx, val);
        break;
    case WR_CMD:
        write_msr(idx, val);
        break;
    default:
        break;
    }

    close(msr_fd);

    return 0;
}
